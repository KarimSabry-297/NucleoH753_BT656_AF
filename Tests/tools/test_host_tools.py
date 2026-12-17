#!/usr/bin/env python3
"""Hardware-free tests for the host tools (CLI helpers + tkinter GUI).

Run with:
    python Tests/tools/test_host_tools.py

A FakeFirmwareLink emulates the UART protocol in memory, so sweeps, captures,
dumps, streaming, error paths and GUI workflows are exercised without a board,
serial port or camera.  GUI tests are skipped if tkinter cannot open a window.
"""

from __future__ import annotations

import argparse
import base64
import contextlib
import io
import json
import math
import sys
import tempfile
import time
import unittest
import zlib
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "Tools"
if str(TOOLS) not in sys.path:
    sys.path.insert(0, str(TOOLS))

import af_capture as cap  # noqa: E402
import af_plot as plot  # noqa: E402
import af_gui  # noqa: E402


class FakeFirmwareLink:
    """In-memory stand-in for af_capture.Link speaking the firmware protocol."""

    def __init__(self, port: str = "FAKE", baud: int = 921600, log=None):
        self.port = port
        self.baud = baud
        self.log = log
        self.rx = bytearray()
        self.commands: list[str] = []
        self.closed = False

        self.source = "camera"
        self.metric = "tenengrad"
        self.scan = (0, 1000)
        self.steps = (100, 20)
        self.settle = 40
        self.avg = 3
        self.retries = 2
        self.simfocus = 500
        self.simnoise = 1
        self.motor_pos = 0
        self.seq = 0
        self.streaming = False
        self.stream_queue_count = 3
        self._stream_pending = 0

        # Test hooks.
        self.pause_sweep = False
        self.af_error: str | None = None
        self.capture_error: str | None = None
        self._pending_af: list[str] | None = None
        self.image: tuple[int, int, bytes] = (4, 3, bytes(range(12)))

    # -- byte stream helpers -------------------------------------------------

    def _emit_line(self, line: str) -> None:
        self.rx.extend(line.encode("ascii") + b"\r\n")

    def _emit_bytes(self, data: bytes) -> None:
        self.rx.extend(data)

    def _score(self, position: int) -> float:
        if self.source == "sim":
            raw = 10000.0 + 90000.0 / (
                1.0 + ((position - self.simfocus) / 180.0) ** 2)
        else:
            raw = 5000.0 + 80000.0 / (
                1.0 + ((position - 500) / 150.0) ** 2)
        return round(raw, 3)

    def _emit_frame(self) -> None:
        self.seq += 1
        score = self._score(self.motor_pos)
        sobel = math.sqrt(score / 2.0)
        self._emit_line(
            f"FRAME,{self.seq},{self.seq * 200},{self.source},"
            f"{self.motor_pos},{self.metric},{score:.3f},{score:.3f},"
            f"{sobel:.3f},0.000,128.00,80.00,51400,180,72,360,144,2100,3400"
        )

    # -- Link interface ------------------------------------------------------

    def close(self) -> None:
        self.closed = True

    def drain(self, idle_s: float = 0.2, max_s: float = 1.0) -> None:
        self.rx.clear()

    def send(self, command: str) -> None:
        command = command.strip()
        self.commands.append(command)
        self._respond(command)

    def collect(self, command: str, idle_s: float = 0.25,
                total_s: float = 3.0) -> list[str]:
        self.drain()
        self.send(command)
        lines = []
        while True:
            idx = self.rx.find(b"\n")
            if idx < 0:
                break
            raw = bytes(self.rx[:idx + 1])
            del self.rx[:idx + 1]
            lines.append(raw.rstrip(b"\r\n").decode("ascii", "replace"))
        return lines

    def read_line(self, deadline: float) -> str | None:
        while True:
            idx = self.rx.find(b"\n")
            if idx >= 0:
                raw = bytes(self.rx[:idx + 1])
                del self.rx[:idx + 1]
                return raw.rstrip(b"\r\n").decode("ascii", "replace")
            if self.streaming and self._stream_pending > 0:
                self._stream_pending -= 1
                self._emit_frame()
                continue
            if time.monotonic() >= deadline:
                return None
            time.sleep(min(0.01, max(0.0, deadline - time.monotonic())))

    def read_exact(self, count: int, deadline: float) -> bytes | None:
        while len(self.rx) < count:
            if time.monotonic() >= deadline:
                return None
            time.sleep(min(0.01, max(0.0, deadline - time.monotonic())))
        raw = bytes(self.rx[:count])
        del self.rx[:count]
        return raw

    # -- firmware command handling ------------------------------------------

    def _respond(self, command: str) -> None:
        parts = command.split()
        name = parts[0]
        if name == "status":
            self._emit_line("STATUS fw=test board=FAKE sysclk=480000000 "
                            "hclk=240000000 pclk1=120000000")
            self._emit_line("STATUS metric=tenengrad lap=off "
                            "roi=180,72,360,144 source=sim stream=off "
                            "period=200ms")
        elif name == "version":
            self._emit_line("VERSION fw=test built=now gcc=fake")
        elif name == "test":
            self._emit_line("TEST luma=pass metric=pass sweep=pass")
        elif name == "help":
            self._emit_line("help - show this list")
            self._emit_line("status - show state")
        elif name == "source" and len(parts) == 2:
            if parts[1] in ("camera", "sim"):
                self.source = parts[1]
                self._emit_line("OK source")
            else:
                self._emit_line("ERR invalid source")
        elif name == "metric" and len(parts) == 2:
            if parts[1] in ("tenengrad", "laplacian"):
                self.metric = parts[1]
                self._emit_line(f"OK metric={parts[1]}")
            else:
                self._emit_line("ERR bad metric")
        elif name == "scan" and len(parts) == 3:
            lo, hi = int(parts[1]), int(parts[2])
            if hi <= lo:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
            else:
                self.scan = (lo, hi)
                self._emit_line("OK scan")
                self._emit_line(f"SCAN {lo}..{hi}")
        elif name == "steps" and len(parts) == 3:
            coarse, fine = int(parts[1]), int(parts[2])
            if coarse <= 0 or fine <= 0:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
            else:
                self.steps = (coarse, fine)
                self._emit_line("OK steps")
        elif name == "settle" and len(parts) == 2:
            value = int(parts[1])
            if 0 <= value <= 60000:
                self.settle = value
                self._emit_line("OK settle")
            else:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
        elif name == "avg" and len(parts) == 2:
            value = int(parts[1])
            if 1 <= value <= 32:
                self.avg = value
                self._emit_line("OK avg")
            else:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
        elif name == "retries" and len(parts) == 2:
            value = int(parts[1])
            if 0 <= value <= 10:
                self.retries = value
                self._emit_line("OK retries")
            else:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
        elif name == "simfocus" and len(parts) == 2:
            self.simfocus = int(parts[1])
            self._emit_line(f"OK simfocus={self.simfocus}")
        elif name == "simnoise" and len(parts) == 2:
            value = int(parts[1])
            if 0 <= value <= 100:
                self.simnoise = value
                self._emit_line(f"OK simnoise={value}%")
            else:
                self._emit_line("ERR invalid settings (range/step/ROI), see help")
        elif name == "stream" and len(parts) == 2:
            if parts[1] == "on":
                self.streaming = True
                self._stream_pending = self.stream_queue_count
                self._emit_line("OK stream=on")
            elif parts[1] == "off":
                self.streaming = False
                self._stream_pending = 0
                self._emit_line("OK stream=off")
            else:
                self._emit_line("ERR bad stream")
        elif name == "cap":
            if self.capture_error:
                self._emit_line(self.capture_error)
                return
            count = int(parts[1]) if len(parts) > 1 else 1
            for _ in range(count):
                self._emit_frame()
        elif name == "dump":
            if self.source != "camera":
                self._emit_line("ERR dump needs a real capture, use 'source camera'")
            elif self.streaming:
                self._emit_line("ERR turn streaming off before 'dump'")
            else:
                width, height, pixels = self.image
                self._emit_bytes(
                    f"P5\n{width} {height}\n255\n".encode("ascii")
                    + pixels + b"DUMP,DONE\r\n")
        elif name == "af" and len(parts) == 2 and parts[1] == "start":
            self._af_start()
        elif name == "af" and len(parts) == 2 and parts[1] == "stop":
            was_active = 1 if self._pending_af is not None else 0
            self._pending_af = None
            self._emit_line(
                f"AF,STOP,was_active={was_active},pos={self.motor_pos}")
        else:
            self._emit_line(f"ERR unknown command '{command}', type help")

    def _af_start(self) -> None:
        coarse_positions = []
        pos = self.scan[0]
        while pos <= self.scan[1] and len(coarse_positions) < 128:
            coarse_positions.append(pos)
            pos += self.steps[0]
        if not coarse_positions:
            coarse_positions = [self.scan[0]]
        coarse_scores = [self._score(p) for p in coarse_positions]
        cbest = max(range(len(coarse_scores)),
                    key=lambda i: coarse_scores[i])
        cbest_pos = coarse_positions[cbest]
        cbest_score = coarse_scores[cbest]
        coarse_step, fine_step = self.steps
        fine_positions = []
        pos = cbest_pos - coarse_step
        while pos <= cbest_pos + coarse_step:
            fine_positions.append(pos)
            pos += fine_step
        fine_scores = [self._score(p) for p in fine_positions]
        fbest = max(range(len(fine_scores)), key=lambda i: fine_scores[i])
        best_pos = fine_positions[fbest]
        best_score = fine_scores[fbest]

        self._emit_line(
            f"AF,START,{self.scan[0]},{self.scan[1]},{self.steps[0]},"
            f"{self.steps[1]},{self.settle},{self.avg},{self.metric}")
        point_lines = []
        for index, (p, s) in enumerate(zip(coarse_positions, coarse_scores), 1):
            point_lines.append(
                f"AF,PT,coarse,{index}/{len(coarse_positions)},{p},{s:.3f}")
        for index, (p, s) in enumerate(zip(fine_positions, fine_scores), 1):
            point_lines.append(
                f"AF,PT,fine,{index}/{len(fine_positions)},{p},{s:.3f}")
        done_line = (
            f"AF,DONE,{best_pos},{best_score:.3f},{cbest_pos},"
            f"{cbest_score:.3f},{len(coarse_positions)},"
            f"{len(fine_positions)},1234")

        if self.af_error:
            for line in point_lines[:1]:
                self._emit_line(line)
            self._emit_line(self.af_error)
            self.motor_pos = coarse_positions[-1]
            return
        if self.pause_sweep:
            for line in point_lines[:2]:
                self._emit_line(line)
            self._pending_af = point_lines[2:] + [done_line]
            self.motor_pos = coarse_positions[1]
            return
        for line in point_lines:
            self._emit_line(line)
        self._emit_line(done_line)
        self.motor_pos = best_pos


def link_factory(**attrs):
    created: list[FakeFirmwareLink] = []

    def factory(port: str, baud: int, log=None) -> FakeFirmwareLink:
        fake = FakeFirmwareLink(port, baud, log)
        for key, value in attrs.items():
            setattr(fake, key, value)
        created.append(fake)
        return fake

    return factory, created


class HostToolTests(unittest.TestCase):
    def test_sweep_commands_builder(self) -> None:
        self.assertEqual(cap.sweep_commands(argparse.Namespace()), [])
        self.assertEqual(cap.sweep_commands(argparse.Namespace(sim=True)),
                         ["source sim"])
        settings = argparse.Namespace(
            source="camera", metric="laplacian", scan=(0, 500),
            steps=(100, 10), settle=20, avg=2, retries=1, simfocus=450,
            simnoise=5)
        self.assertEqual(cap.sweep_commands(settings), [
            "source camera", "metric laplacian", "scan 0 500",
            "steps 100 10", "settle 20", "avg 2", "retries 1",
            "simfocus 450", "simnoise 5",
        ])

    def test_execute_sweep_simulated(self) -> None:
        fake = FakeFirmwareLink()
        settings = argparse.Namespace(
            source="sim", metric="tenengrad", scan=(0, 1000),
            steps=(100, 20), settle=0, avg=1, retries=1, simfocus=500,
            simnoise=0)
        events = []
        result = cap.execute_sweep(
            fake, settings, 5.0, on_event=lambda k, p: events.append((k, p)),
            echo=lambda _line: None)
        self.assertEqual(fake.commands[:9], [
            "source sim", "metric tenengrad", "scan 0 1000",
            "steps 100 20", "settle 0", "avg 1", "retries 1",
            "simfocus 500", "simnoise 0",
        ])
        self.assertEqual(fake.commands[-1], "af start")
        self.assertEqual(len(result["points"]), 22)
        self.assertEqual(result["points"][0],
                         {"phase": "coarse", "index": 1, "total": 11,
                          "position": 0, "score": result["points"][0]["score"]})
        self.assertEqual(result["summary"]["best_position"], 500)
        self.assertAlmostEqual(result["summary"]["best_score"], 100000.0, 3)
        self.assertEqual(result["start"]["scan_max"], 1000)
        kinds = [kind for kind, _ in events]
        self.assertEqual(kinds.count("point"), 22)
        self.assertIn("start", kinds)
        self.assertIn("done", kinds)

        # Without settings only 'af start' is sent.
        fake2 = FakeFirmwareLink()
        cap.execute_sweep(fake2, argparse.Namespace(), 5.0)
        self.assertEqual(fake2.commands, ["af start"])

    def test_execute_sweep_errors(self) -> None:
        fake = FakeFirmwareLink()
        with self.assertRaises(RuntimeError) as ctx:
            cap.execute_sweep(
                fake, argparse.Namespace(scan=(100, 100)), 3.0)
        self.assertIn("ERR invalid settings", str(ctx.exception))

        fake = FakeFirmwareLink()
        fake.af_error = "AF,ERR,-3"
        with self.assertRaises(RuntimeError) as ctx:
            cap.execute_sweep(fake, argparse.Namespace(), 3.0)
        self.assertIn("AF,ERR,-3", str(ctx.exception))

    def test_execute_sweep_stop(self) -> None:
        fake = FakeFirmwareLink()
        fake.pause_sweep = True
        stop_event = __import__("threading").Event()
        seen = []

        def on_event(kind, payload):
            if kind == "point":
                seen.append(payload)
                if len(seen) >= 2:
                    stop_event.set()

        with self.assertRaises(cap.SweepStopped) as ctx:
            cap.execute_sweep(fake, argparse.Namespace(), 5.0,
                              on_event=on_event, stop_event=stop_event)
        self.assertEqual(len(ctx.exception.result["points"]), 2)
        self.assertEqual(ctx.exception.result["summary"], {})
        self.assertIn("af stop", fake.commands)

    def test_capture_dump_monitor_cli_paths(self) -> None:
        with tempfile.TemporaryDirectory() as tmp_text:
            tmp = Path(tmp_text)

            # Capture through the CLI command handler.
            fake = FakeFirmwareLink()
            frames_path = tmp / "frames.csv"
            args = argparse.Namespace(
                port="FAKE", baud=921600, timeout=5.0, raw_log=None,
                count=3, out=str(frames_path))
            with mock.patch.object(cap, "open_link", return_value=fake), \
                    contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(cap.cmd_capture(args), 0)
            self.assertTrue(fake.closed)
            self.assertEqual(fake.commands, ["cap 3"])
            rows, fields = plot.read_rows(frames_path)
            self.assertEqual(fields, cap.FRAME_COLUMNS)
            self.assertEqual(len(rows), 3)
            frames, kind = plot.load_frames(frames_path)
            self.assertEqual(kind["kind"], "frames")
            self.assertIn("3 frame(s)", plot.format_frames_summary(frames))

            # Sweep through the CLI command handler (simulated firmware).
            fake = FakeFirmwareLink()
            points_path = tmp / "af_points.csv"
            args = argparse.Namespace(
                port="FAKE", baud=921600, timeout=5.0, raw_log=None,
                out=str(points_path), summary=None, sim=True,
                metric="tenengrad", scan=(0, 1000), steps=(100, 20),
                settle=40, avg=3, retries=2, simfocus=480, simnoise=0)
            with mock.patch.object(cap, "open_link", return_value=fake), \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(cap.cmd_sweep(args), 0)
            self.assertIn("best pos=480", out.getvalue())
            summary_path = points_path.with_suffix(".json")
            self.assertTrue(points_path.exists())
            self.assertTrue(summary_path.exists())
            points, _ = plot.load_points(points_path)
            self.assertEqual(len(points), 22)
            summary = json.loads(summary_path.read_text(encoding="utf-8"))
            self.assertEqual(summary["summary"]["best_position"], 480)
            self.assertEqual(len(summary["points"]), 22)
            peak, _delta = plot.parabolic_peak(points)
            self.assertAlmostEqual(peak, 480.0, delta=0.01)
            self.assertIn("measured peak: position 480",
                          plot.format_table(points))
            with contextlib.redirect_stdout(io.StringIO()) as text_out:
                self.assertEqual(plot.main([str(points_path)]), 0)
            self.assertIn("parabolic estimate", text_out.getvalue())

            # Dump through the CLI command handler.
            fake = FakeFirmwareLink()
            fake.image = (6, 4, bytes(range(24)))
            pgm_path = tmp / "frame.pgm"
            args = argparse.Namespace(
                port="FAKE", baud=921600, timeout=5.0, raw_log=None,
                out=str(pgm_path))
            with mock.patch.object(cap, "open_link", return_value=fake), \
                    contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(cap.cmd_dump(args), 0)
            self.assertEqual(fake.commands,
                             ["stream off", "source camera", "dump"])
            width, height, pixels = cap.parse_pgm(pgm_path.read_bytes())
            self.assertEqual((width, height, pixels), fake.image)

            # Monitor through the CLI command handler.
            fake = FakeFirmwareLink()
            fake.stream_queue_count = 2
            mon_path = tmp / "monitor.csv"
            args = argparse.Namespace(
                port="FAKE", baud=921600, timeout=5.0, raw_log=None,
                out=str(mon_path), duration=0.15)
            with mock.patch.object(cap, "open_link", return_value=fake), \
                    contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(cap.cmd_monitor(args), 0)
            self.assertEqual(fake.commands, ["stream on", "stream off"])
            rows, _ = plot.read_rows(mon_path)
            self.assertEqual(len(rows), 2)

            # Capture error propagates through main() as exit code 1.
            fake = FakeFirmwareLink()
            fake.capture_error = "ERR capture failed rc=-3"
            bad_path = tmp / "bad.csv"
            with mock.patch.object(cap, "open_link", return_value=fake), \
                    contextlib.redirect_stdout(io.StringIO()), \
                    contextlib.redirect_stderr(io.StringIO()) as err:
                rc = cap.main(["capture", "--port", "FAKE", "--count", "2",
                               "--out", str(bad_path)])
            self.assertEqual(rc, 1)
            self.assertIn("ERR capture failed rc=-3", err.getvalue())
            self.assertFalse(bad_path.exists())

    def test_parse_pgm_roundtrip_and_errors(self) -> None:
        payload = b"P5\n2 2\n255\n" + bytes([0, 64, 128, 255])
        self.assertEqual(cap.parse_pgm(payload),
                         (2, 2, bytes([0, 64, 128, 255])))
        with tempfile.TemporaryDirectory() as tmp_text:
            path = Path(tmp_text) / "x.pgm"
            cap.write_pgm(path, 2, 2, bytes([0, 64, 128, 255]))
            self.assertEqual(path.read_bytes()[:3], b"P5\n")
            self.assertEqual(cap.parse_pgm(path.read_bytes()),
                             cap.parse_pgm(payload))
        with self.assertRaises(ValueError):
            cap.parse_pgm(b"P5\n2 2\n255\n" + bytes(3))
        with self.assertRaises(ValueError):
            cap.parse_pgm(b"P2\n2 2\n255\n0 0 0 0")
        with self.assertRaises(ValueError):
            cap.parse_pgm(b"P5\n2 2\n65535\n" + bytes(8))

    def test_gui_image_helpers(self) -> None:
        pixels = bytes([0, 64, 128, 255])
        png = af_gui.encode_gray_png(2, 2, pixels)
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n"))
        pos = 8
        chunks = []
        while pos < len(png):
            length = int.from_bytes(png[pos:pos + 4], "big")
            tag = png[pos + 4:pos + 8]
            data = png[pos + 8:pos + 8 + length]
            chunks.append((tag, data))
            pos += 12 + length
        self.assertEqual(chunks[0][0], b"IHDR")
        self.assertEqual(chunks[0][1], bytes([0, 0, 0, 2, 0, 0, 0, 2, 8, 0, 0, 0, 0]))
        raw = zlib.decompress(chunks[1][1])
        self.assertEqual(raw, bytes([0, 0, 64, 0, 128, 255]))
        with self.assertRaises(ValueError):
            af_gui.encode_gray_png(2, 2, bytes(3))
        self.assertEqual(af_gui.fit_size(720, 288, 360, 240), (360, 144))
        self.assertEqual(af_gui.fit_size(100, 50, 360, 240), (100, 50))
        self.assertEqual(af_gui.fit_size(50, 200, 100, 200), (50, 200))
        source = bytes([0, 100, 200, 255, 10, 50, 150, 250])
        self.assertEqual(af_gui.resize_gray(4, 2, source, 2, 1),
                         bytes([40, 213]))
        # base64 PNG data is accepted by the installed Tk.
        import tkinter as tk
        try:
            root = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(f"Tk not available: {exc}")
        try:
            root.withdraw()
            photo = tk.PhotoImage(
                master=root, data=base64.b64encode(png).decode("ascii"))
            self.assertEqual((photo.width(), photo.height()), (2, 2))
        finally:
            root.destroy()


class GuiSimulationTests(unittest.TestCase):
    def setUp(self) -> None:
        import tkinter as tk
        try:
            self.root = tk.Tk()
        except tk.TclError as exc:
            self.skipTest(f"Tk not available: {exc}")
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self._comports = mock.patch.object(cap.list_ports, "comports",
                                           return_value=[])
        self._comports.start()
        self.addCleanup(self._comports.stop)
        self._orig_link = cap.Link
        self.addCleanup(setattr, cap, "Link", self._orig_link)
        self.factory, self.links = link_factory()
        cap.Link = self.factory
        self.app = af_gui.AfGui(self.root, port="FAKE", baud=921600)
        self.addCleanup(self.destroy_app)
        self.root.update()

    def destroy_app(self) -> None:
        try:
            self.app._on_close()
        except Exception:
            pass

    def pump(self, condition, timeout: float = 10.0) -> bool:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            self.root.update()
            if condition():
                return True
            time.sleep(0.01)
        self.root.update()
        return bool(condition())

    def use_fake(self, **attrs) -> list[FakeFirmwareLink]:
        factory, created = link_factory(**attrs)
        cap.Link = factory
        self.factory, self.links = factory, created
        return created

    def log_text(self) -> str:
        return self.app.log_text.get("1.0", "end-1c")

    def test_initial_state_and_validation(self) -> None:
        app = self.app
        self.assertEqual(len(app.notebook.tabs()), 6)
        self.assertEqual(app.port_var.get(), "FAKE")
        self.assertEqual(app.sweep_source_var.get(), "camera")
        self.assertTrue(app.sweep_sim_widgets[0].instate(["disabled"]))
        app.sweep_source_var.set("sim")
        app._update_sweep_config_state()
        self.assertFalse(app.sweep_sim_widgets[0].instate(["disabled"]))
        self.assertIn("ready", self.log_text().lower())

        app.sweep_scan_min_var.set("500")
        app.sweep_scan_max_var.set("100")
        app._on_sweep_start()
        self.assertFalse(app.busy)
        self.assertIn("scan max must be greater", self.log_text())
        app.sweep_scan_max_var.set("900")
        app.sweep_avg_var.set("0")
        app._on_sweep_start()
        self.assertFalse(app.busy)
        self.assertIn("avg frames must be between 1 and 32", self.log_text())
        self.assertEqual(len(self.links), 0)

    def test_sweep_simulation_and_plot(self) -> None:
        app = self.app
        app.sweep_source_var.set("sim")
        app._update_sweep_config_state()
        app.sweep_scan_min_var.set("0")
        app.sweep_scan_max_var.set("900")
        app.sweep_coarse_var.set("90")
        app.sweep_fine_var.set("18")
        app.sweep_simfocus_var.set("450")
        app.sweep_simnoise_var.set("0")
        points_path = Path(self.tmp.name) / "af_points.csv"
        summary_path = Path(self.tmp.name) / "af_points.json"
        app.sweep_out_var.set(str(points_path))
        app.sweep_summary_path_var.set(str(summary_path))
        app._on_sweep_start()
        self.assertTrue(app.busy)
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertEqual(len(app.sweep_tree.get_children()), 22)
        self.assertIn("Best position 450", app.sweep_result_var.get())
        self.assertIn("Sweep complete", app.status_var.get())
        self.assertEqual(
            app.sweep_status_var.get(),
            "Done — best pos 450, score 100000.000")
        self.assertEqual(app.last_sweep_out, str(points_path))
        self.assertTrue(points_path.exists())
        self.assertTrue(summary_path.exists())
        summary = json.loads(summary_path.read_text(encoding="utf-8"))
        self.assertEqual(summary["summary"]["best_position"], 450)
        self.assertEqual(len(summary["points"]), 22)
        fake = self.links[-1]
        self.assertIn("source sim", fake.commands)
        self.assertIn("scan 0 900", fake.commands)
        self.assertIn("steps 90 18", fake.commands)
        self.assertEqual(fake.commands[-1], "af start")
        self.assertTrue(fake.closed)
        self.assertTrue(app.sweep_chart.series)
        self.assertFalse(app.sweep_plot_btn.instate(["disabled"]))
        self.assertNotIn("ERROR", self.log_text())

        # Open the generated CSV in the Plot tab.
        app._on_sweep_plot()
        self.root.update()
        self.assertEqual(app.plot_mode_var.get(), "auto")
        self.assertEqual(app._plot_state["mode"], "sweep")
        plot_summary = app.plot_summary.get("1.0", "end-1c")
        self.assertIn("measured peak: position 450", plot_summary)
        self.assertIn("parabolic estimate", plot_summary)
        self.assertEqual(len(app.plot_chart.series), 2)
        self.assertEqual(app.plot_chart.best[0], 450.0)
        self.assertFalse(app.plot_png_btn.instate(["disabled"]))

    def test_sweep_stop_simulation(self) -> None:
        self.use_fake(pause_sweep=True)
        app = self.app
        app.sweep_source_var.set("sim")
        app._update_sweep_config_state()
        points_path = Path(self.tmp.name) / "partial.csv"
        summary_path = Path(self.tmp.name) / "partial.json"
        app.sweep_out_var.set(str(points_path))
        app.sweep_summary_path_var.set(str(summary_path))
        app._on_sweep_start()
        self.assertTrue(self.pump(
            lambda: len(app.sweep_tree.get_children()) >= 2))
        app._on_sweep_stop()
        self.assertTrue(self.pump(lambda: not app.busy))
        fake = self.links[-1]
        self.assertIn("af stop", fake.commands)
        self.assertEqual(len(app.sweep_tree.get_children()), 2)
        self.assertIn("Stopped after 2 point(s)", app.sweep_result_var.get())
        self.assertTrue(app.sweep_status_var.get().startswith("Stopped"))
        self.assertTrue(points_path.exists())
        payload = json.loads(summary_path.read_text(encoding="utf-8"))
        self.assertTrue(payload["stopped"])
        self.assertEqual(len(payload["points"]), 2)
        self.assertEqual(payload["summary"], {})
        self.assertFalse(app.sweep_stop_btn.instate(["!disabled"]))
        self.assertIn("Sweep stopped", app.status_var.get())

    def test_capture_simulation(self) -> None:
        app = self.app
        app.cap_count_var.set("3")
        frames_path = Path(self.tmp.name) / "frames.csv"
        app.cap_out_var.set(str(frames_path))
        app._on_capture()
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertEqual(len(app.cap_tree.get_children()), 3)
        self.assertTrue(frames_path.exists())
        rows, _ = plot.read_rows(frames_path)
        self.assertEqual(len(rows), 3)
        self.assertIn("Captured 3/3 frame(s)", app.cap_status_var.get())
        self.assertEqual(app.last_capture_out, str(frames_path))
        self.assertEqual(self.links[-1].commands, ["cap 3"])
        app._on_capture_plot()
        self.root.update()
        self.assertEqual(app._plot_state["mode"], "frames")
        self.assertIn("3 frame(s)", app.plot_summary.get("1.0", "end-1c"))

    def test_dump_simulation_and_preview(self) -> None:
        app = self.app
        image = (6, 4, bytes(range(24)))
        self.use_fake(image=image)
        pgm_path = Path(self.tmp.name) / "frame.pgm"
        png_path = Path(self.tmp.name) / "preview.png"
        app.dump_out_var.set(str(pgm_path))
        app._on_dump()
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertTrue(pgm_path.exists())
        self.assertEqual(cap.parse_pgm(pgm_path.read_bytes()), image)
        self.assertEqual(app._preview_raw, image)
        self.assertIn("6x4 luma", app.dump_info_var.get())
        self.assertIn("min 0", app.dump_info_var.get())
        self.assertIn("max 23", app.dump_info_var.get())
        self.root.update()
        self.assertEqual(app.dump_progress["value"], 24)
        if app.dump_canvas.winfo_width() > 2:
            self.assertIsNotNone(app._preview_photo)
            self.assertTrue(app.dump_canvas.find_all())
        with mock.patch.object(af_gui.filedialog, "asksaveasfilename",
                               return_value=str(png_path)):
            app._on_save_preview_png()
        self.assertTrue(png_path.read_bytes().startswith(b"\x89PNG"))
        self.assertIn("Saved PNG preview", app.status_var.get())
        self.assertEqual(self.links[-1].commands,
                         ["stream off", "source camera", "dump"])

    def test_monitor_simulation_and_stop(self) -> None:
        self.use_fake(stream_queue_count=3)
        app = self.app
        app.mon_duration_var.set("0")
        mon_path = Path(self.tmp.name) / "monitor.csv"
        app.mon_out_var.set(str(mon_path))
        app._on_monitor_start()
        self.assertTrue(self.pump(
            lambda: len(app.mon_tree.get_children()) >= 3))
        app._on_monitor_stop()
        self.assertTrue(self.pump(lambda: not app.busy))
        fake = self.links[-1]
        self.assertEqual(fake.commands, ["stream on", "stream off"])
        self.assertEqual(len(app.mon_tree.get_children()), 3)
        self.assertTrue(mon_path.exists())
        rows, _ = plot.read_rows(mon_path)
        self.assertEqual(len(rows), 3)
        self.assertEqual(app.last_monitor_out, str(mon_path))
        self.assertIn("Monitor finished: 3 frame(s)", app.status_var.get())
        self.assertTrue(app.mon_chart.series)
        app._on_monitor_plot()
        self.root.update()
        self.assertEqual(app._plot_state["mode"], "frames")
        self.assertIn("best frame", app.plot_summary.get("1.0", "end-1c"))

    def test_status_selftest_and_console(self) -> None:
        app = self.app
        app._on_status()
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertIn("STATUS fw=test", self.log_text())
        app._on_selftest()
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertIn("TEST luma=pass", self.log_text())
        self.assertIn("Self-test passed", app.status_var.get())

        app.console_cmd_var.set("version")
        app._on_console_send()
        self.assertTrue(self.pump(lambda: not app.busy))
        self.assertIn("VERSION fw=test", self.log_text())
        self.assertEqual(app.console_cmd_var.get(), "")

        app.console_cmd_var.set("dump")
        app._on_console_send()
        self.assertFalse(app.busy)
        self.assertIn("Dump / Preview tab", self.log_text())

    def test_plot_errors_are_reported(self) -> None:
        app = self.app
        app._load_plot_file(Path(self.tmp.name) / "missing.csv")
        self.assertIn("file not found", self.log_text())
        bad_csv = Path(self.tmp.name) / "bad.csv"
        bad_csv.write_text("foo,bar\n1,2\n", encoding="utf-8")
        app._load_plot_file(bad_csv)
        self.assertIn("expected an af_points.csv", self.log_text())
        self.assertIsNone(app._plot_state)


if __name__ == "__main__":
    unittest.main(verbosity=2)
