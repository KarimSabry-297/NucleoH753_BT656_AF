#!/usr/bin/env python3
"""Host-side companion for the NUCLEO-H753ZI BT.656 autofocus firmware.

The firmware exposes a line-oriented console on the ST-LINK virtual COM port
(921600 baud, 8N1).  This script drives it and stores the results as CSV/PGM:

    python af_capture.py --list
    python af_capture.py info --port COM5
    python af_capture.py selftest --port COM5
    python af_capture.py capture --port COM5 --count 10 --out frames.csv
    python af_capture.py sweep --port COM5 --sim --out af_points.csv
    python af_capture.py dump --port COM5 --out frame.pgm
    python af_capture.py monitor --port COM5 --out frames.csv

Requires pyserial (python -m pip install pyserial).  The protocol, parsing and
file helpers in this module are shared with the desktop GUI in af_gui.py.
"""

from __future__ import annotations

import argparse
import csv
import json
import sys
import threading
import time
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:  # pragma: no cover - environment dependent
    sys.exit("pyserial is required: python -m pip install pyserial")


BAUD_DEFAULT = 921600

FRAME_COLUMNS = [
    "seq", "time_ms", "source", "motor_pos", "metric", "score",
    "tenengrad", "sobel_rms", "laplacian_variance", "mean_luma", "std_luma",
    "grad_pixels", "roi_x", "roi_y", "roi_w", "roi_h", "capture_us",
    "metric_us",
]

POINT_COLUMNS = ["phase", "index", "total", "position", "score"]


class SweepStopped(RuntimeError):
    """A sweep was aborted via stop_event; .result holds the partial data."""

    def __init__(self, result: dict, message: str = "sweep stopped"):
        super().__init__(message)
        self.result = result


# ---------------------------------------------------------------------------
# Serial link
# ---------------------------------------------------------------------------


def find_default_port() -> str | None:
    """Pick the ST-LINK VCP if there is one, else the only serial port."""
    ports = list(list_ports.comports())
    for port in ports:
        text = f"{port.description} {port.manufacturer}".lower()
        if "stlink" in text or "st-link" in text or "stmicro" in text:
            return port.device
    if len(ports) == 1:
        return ports[0].device
    return None


def resolve_port(port: str | None) -> str:
    chosen = port or find_default_port()
    if not chosen:
        ports = ", ".join(p.device for p in list_ports.comports()) or "none"
        raise RuntimeError(
            f"no port selected (available: {ports}); "
            "use --port COMx, --list, or pick a port in the GUI"
        )
    return chosen


def open_link(args: argparse.Namespace) -> "Link":
    port = resolve_port(args.port)
    log = None
    if getattr(args, "raw_log", None):
        log = open(args.raw_log, "w", encoding="utf-8", newline="\n")
    return Link(port, args.baud, log=log)


class Link:
    """Buffered line reader that can also stream a binary PGM payload."""

    def __init__(self, port: str, baud: int, log=None):
        self.ser = serial.Serial(port, baud, timeout=0.05)
        self.buf = bytearray()
        self.log = log
        self.port = port

    def close(self) -> None:
        try:
            self.ser.close()
        finally:
            if self.log is not None:
                self.log.close()
                self.log = None

    # -- low level ---------------------------------------------------------

    def _fill(self, deadline: float) -> bool:
        remaining = deadline - time.monotonic()
        if remaining <= 0.0:
            return False
        self.ser.timeout = max(0.005, min(0.05, remaining))
        chunk = self.ser.read(self.ser.in_waiting or 1)
        if chunk:
            self.buf.extend(chunk)
            return True
        return False

    def read_line(self, deadline: float) -> str | None:
        """Return one line without CR/LF, or None when the deadline passes."""
        while True:
            idx = self.buf.find(b"\n")
            if idx >= 0:
                raw = bytes(self.buf[: idx + 1])
                del self.buf[: idx + 1]
                line = raw.rstrip(b"\r\n").decode("ascii", "replace")
                if self.log is not None:
                    self.log.write(line + "\n")
                    self.log.flush()
                return line
            if time.monotonic() >= deadline:
                return None
            self._fill(deadline)

    def read_exact(self, count: int, deadline: float) -> bytes | None:
        while len(self.buf) < count:
            if time.monotonic() >= deadline:
                return None
            self._fill(deadline)
        raw = bytes(self.buf[:count])
        del self.buf[:count]
        return raw

    def send(self, command: str) -> None:
        self.ser.write(command.encode("ascii") + b"\r\n")
        self.ser.flush()

    # -- high level --------------------------------------------------------

    def drain(self, idle_s: float = 0.2, max_s: float = 1.0) -> None:
        """Discard stale output (boot banner, previous command replies)."""
        deadline = time.monotonic() + max_s
        last = time.monotonic()
        while time.monotonic() < deadline:
            if self.read_line(time.monotonic() + 0.05) is None:
                if time.monotonic() - last >= idle_s:
                    return
            else:
                last = time.monotonic()

    def collect(self, command: str, idle_s: float = 0.25,
                total_s: float = 3.0) -> list[str]:
        """Send a command and return its reply lines until the link goes idle."""
        self.drain()
        self.send(command)
        lines: list[str] = []
        deadline = time.monotonic() + total_s
        while time.monotonic() < deadline:
            line = self.read_line(min(time.monotonic() + idle_s, deadline))
            if line is None:
                if lines:
                    break
            else:
                lines.append(line)
        return lines


def print_lines(lines: list[str]) -> None:
    for line in lines:
        print(line)


def fail_on_error(lines: list[str], command: str) -> None:
    for line in lines:
        if line.startswith("ERR"):
            raise RuntimeError(f"'{command}' failed: {line}")


# ---------------------------------------------------------------------------
# Parsers
# ---------------------------------------------------------------------------


def parse_frame(line: str) -> dict:
    fields = line.split(",")
    if len(fields) != 19 or fields[0] != "FRAME":
        raise ValueError(f"malformed FRAME line: {line}")
    values = fields[1:]
    row = {}
    for name, value in zip(FRAME_COLUMNS, values):
        if name in ("source", "metric"):
            row[name] = value
        elif name in ("seq", "time_ms", "motor_pos", "grad_pixels",
                      "roi_x", "roi_y", "roi_w", "roi_h",
                      "capture_us", "metric_us"):
            row[name] = int(value)
        else:
            row[name] = float(value)
    return row


def parse_af_start(line: str) -> dict:
    fields = line.split(",")
    if len(fields) != 9 or fields[0] != "AF" or fields[1] != "START":
        raise ValueError(f"malformed AF,START line: {line}")
    return {
        "scan_min": int(fields[2]),
        "scan_max": int(fields[3]),
        "coarse_step": int(fields[4]),
        "fine_step": int(fields[5]),
        "settle_ms": int(fields[6]),
        "avg_frames": int(fields[7]),
        "metric": fields[8],
    }


def parse_af_point(line: str) -> dict:
    fields = line.split(",")
    if len(fields) != 6 or fields[0] != "AF" or fields[1] != "PT":
        raise ValueError(f"malformed AF,PT line: {line}")
    index, total = fields[3].split("/")
    return {
        "phase": fields[2],
        "index": int(index),
        "total": int(total),
        "position": int(fields[4]),
        "score": float(fields[5]),
    }


def parse_af_done(line: str) -> dict:
    fields = line.split(",")
    if len(fields) != 9 or fields[0] != "AF" or fields[1] != "DONE":
        raise ValueError(f"malformed AF,DONE line: {line}")
    return {
        "best_position": int(fields[2]),
        "best_score": float(fields[3]),
        "coarse_best_position": int(fields[4]),
        "coarse_best_score": float(fields[5]),
        "coarse_points": int(fields[6]),
        "fine_points": int(fields[7]),
        "elapsed_ms": int(fields[8]),
    }


# ---------------------------------------------------------------------------
# Reusable operations (shared by the CLI and the tkinter GUI)
# ---------------------------------------------------------------------------


def sweep_commands(settings) -> list[str]:
    """Build the firmware configuration commands for a sweep.

    settings is normally an argparse.Namespace, but any object exposing the
    optional attributes sim, source, metric, scan, steps, settle, avg,
    retries, simfocus and simnoise works.
    """
    def opt(name, default=None):
        return getattr(settings, name, default)

    commands: list[str] = []
    source = opt("source")
    if opt("sim", False) and not source:
        source = "sim"
    if source:
        commands.append(f"source {source}")
    if opt("metric"):
        commands.append(f"metric {opt('metric')}")
    scan = opt("scan")
    if scan:
        commands.append(f"scan {int(scan[0])} {int(scan[1])}")
    steps = opt("steps")
    if steps:
        commands.append(f"steps {int(steps[0])} {int(steps[1])}")
    for name in ("settle", "avg", "retries", "simfocus", "simnoise"):
        value = opt(name)
        if value is not None:
            commands.append(f"{name} {int(value)}")
    return commands


def configure(link: Link, settings, echo=print,
              on_command=None) -> list[tuple[str, list[str]]]:
    """Apply optional settings before starting a sweep."""
    replies: list[tuple[str, list[str]]] = []
    for command in sweep_commands(settings):
        if on_command is not None:
            on_command(command)
        lines = link.collect(command)
        fail_on_error(lines, command)
        replies.append((command, lines))
        for line in lines:
            if line.startswith("OK"):
                echo(line)
    return replies


def execute_sweep(link: Link, settings, timeout: float, on_event=None,
                  stop_event: "threading.Event | None" = None,
                  echo=None, on_command=None) -> dict:
    """Configure (if requested), run 'af start' and collect the sweep result.

    on_event(kind, payload) is called with kind in 'command', 'start', 'point',
    'done' and 'line'.  If stop_event is set the function sends 'af stop' and
    raises SweepStopped carrying the partial result.
    """
    def emit(kind, payload=None):
        if on_event is not None:
            on_event(kind, payload)

    configure(link, settings, echo=echo or (lambda _line: None),
              on_command=on_command)
    link.drain()
    link.send("af start")
    emit("command", "af start")

    start_info: dict = {}
    summary: dict = {}
    points: list[dict] = []
    error: str | None = None
    stopped = False
    seen_start = False
    stop_sent = False
    deadline = time.monotonic() + timeout

    while True:
        now = time.monotonic()
        if now >= deadline:
            if stop_sent:
                raise RuntimeError("timed out waiting for AF,STOP")
            if not seen_start:
                raise RuntimeError("no reply to 'af start'")
            raise RuntimeError("timed out waiting for AF,DONE")
        if (stop_event is not None and stop_event.is_set()
                and not stop_sent and not summary):
            link.send("af stop")
            emit("command", "af stop")
            stop_sent = True
            deadline = max(deadline, now + 10.0)
        line = link.read_line(min(deadline, now + 0.1))
        if line is None:
            continue
        if line.startswith("AF,START"):
            start_info = parse_af_start(line)
            seen_start = True
            emit("start", start_info)
        elif line.startswith("AF,PT,"):
            point = parse_af_point(line)
            points.append(point)
            emit("point", point)
        elif line.startswith("AF,DONE"):
            summary = parse_af_done(line)
            emit("done", summary)
            break
        elif line.startswith("AF,ERR"):
            error = line
            emit("line", line)
            break
        elif line.startswith("ERR"):
            error = line
            emit("line", line)
            break
        elif line.startswith("AF,STOP"):
            emit("line", line)
            if stop_sent:
                stopped = True
                break
            error = f"sweep stopped: {line}"
            break
        else:
            emit("line", line)

    if stopped:
        raise SweepStopped({"start": start_info, "points": points,
                            "summary": {}})
    if error:
        raise RuntimeError(error)
    return {"start": start_info, "points": points, "summary": summary}


def save_sweep_outputs(out: Path | str, summary_path: Path | str,
                       start_info: dict, points: list[dict], summary: dict,
                       stopped: bool = False) -> None:
    with open(out, "w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=POINT_COLUMNS)
        writer.writeheader()
        writer.writerows(points)
    payload = {"start": start_info, "summary": summary, "points": points}
    if stopped:
        payload["stopped"] = True
    with open(summary_path, "w", encoding="utf-8") as handle:
        json.dump(payload, handle, indent=2)


def capture_frames(link: Link, count: int, timeout: float, on_frame=None,
                   on_line=None, stop_event=None) -> list[dict]:
    """Send 'cap <count>' and collect up to count FRAME records."""
    frames: list[dict] = []
    link.drain()
    link.send(f"cap {count}")
    deadline = time.monotonic() + max(timeout, 5.0 * count)
    while len(frames) < count:
        if stop_event is not None and stop_event.is_set():
            break
        now = time.monotonic()
        if now >= deadline:
            break
        line = link.read_line(min(deadline, now + 0.1))
        if line is None:
            continue
        if line.startswith("FRAME,"):
            row = parse_frame(line)
            frames.append(row)
            if on_frame is not None:
                on_frame(row)
        elif line.startswith("ERR"):
            if on_line is not None:
                on_line(line)
            raise RuntimeError(line)
        elif line and on_line is not None:
            on_line(line)
    return frames


def save_frames_csv(path: Path | str, frames: list[dict]) -> None:
    with open(path, "w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=FRAME_COLUMNS)
        writer.writeheader()
        writer.writerows(frames)


def parse_pgm(data: bytes) -> tuple[int, int, bytes]:
    """Parse a binary P5 PGM (8-bit) image from bytes."""
    tokens: list[bytes] = []
    pos = 0
    size = len(data)
    while len(tokens) < 4:
        while pos < size:
            byte = data[pos:pos + 1]
            if byte in b" \t\r\n":
                pos += 1
            elif byte == b"#":
                while pos < size and data[pos:pos + 1] not in (b"\n", b"\r"):
                    pos += 1
            else:
                break
        start = pos
        while pos < size and data[pos:pos + 1] not in b" \t\r\n#":
            pos += 1
        if start == pos:
            raise ValueError("truncated or malformed PGM header")
        tokens.append(data[start:pos])
    if tokens[0] != b"P5":
        raise ValueError(f"unsupported PGM format {tokens[0]!r}; expected P5")
    try:
        width = int(tokens[1])
        height = int(tokens[2])
        maxval = int(tokens[3])
    except ValueError as exc:
        raise ValueError("malformed PGM header numbers") from exc
    if width <= 0 or height <= 0:
        raise ValueError(f"invalid PGM dimensions {width}x{height}")
    if maxval != 255:
        raise ValueError(f"unsupported PGM maxval {maxval}; expected 255")
    if pos >= size or data[pos:pos + 1] not in b" \t\r\n":
        raise ValueError("PGM header is missing its raster separator")
    pos += 1
    expected = width * height
    pixels = data[pos:pos + expected]
    if len(pixels) != expected:
        raise ValueError(
            f"truncated PGM raster: got {len(pixels)} of {expected} bytes"
        )
    return width, height, pixels


def write_pgm(path: Path | str, width: int, height: int,
              pixels: bytes) -> None:
    with open(path, "wb") as handle:
        handle.write(f"P5\n{width} {height}\n255\n".encode("ascii"))
        handle.write(pixels)


def dump_frame(link: Link, timeout: float, on_line=None, on_progress=None,
               on_command=None) -> dict:
    """Download the latest luma field as a PGM payload.

    Returns a dict with width, height, pixels and trailer.  The caller checks
    the trailer (normally 'DUMP,DONE...').
    """
    def command(cmd: str) -> None:
        if on_command is not None:
            on_command(cmd)
        lines = link.collect(cmd)
        fail_on_error(lines, cmd)
        if on_line is not None:
            for line in lines:
                if line:
                    on_line(line)

    # dump requires camera source and streaming off.
    command("stream off")
    command("source camera")
    link.drain()
    if on_command is not None:
        on_command("dump")
    link.send("dump")

    deadline = time.monotonic() + timeout
    while True:
        line = link.read_line(deadline)
        if line is None:
            raise RuntimeError("no reply to 'dump'")
        if line.startswith("ERR"):
            raise RuntimeError(line)
        if line == "P5":
            break

    dims = link.read_line(deadline)
    maxval = link.read_line(deadline)
    if dims is None or maxval is None:
        raise RuntimeError("truncated PGM header")
    try:
        width, height = (int(part) for part in dims.split())
    except ValueError as exc:
        raise RuntimeError(f"malformed PGM dimensions: {dims!r}") from exc
    if maxval.strip() != "255":
        raise RuntimeError(f"unsupported PGM maxval: {maxval!r}")

    total = width * height
    deadline = time.monotonic() + timeout
    chunks: list[bytes] = []
    got = 0
    while got < total:
        chunk = link.read_exact(min(8192, total - got), deadline)
        if chunk is None:
            raise RuntimeError(
                f"timed out after {got} of {total} pixel bytes"
            )
        chunks.append(chunk)
        got += len(chunk)
        if on_progress is not None:
            on_progress(got, total)
    pixels = b"".join(chunks)
    trailer = link.read_line(deadline)
    return {"width": width, "height": height, "pixels": pixels,
            "trailer": trailer}


def stream_frames(link: Link, duration: float | None, on_frame=None,
                  on_line=None, stop_event=None, on_start=None,
                  on_interrupted=None) -> list[dict]:
    """Enable periodic streaming and collect FRAME records.

    Stops after duration seconds (None = forever), when stop_event is set or
    on Ctrl+C.  Streaming is always turned off again before returning.
    """
    frames: list[dict] = []
    stop_at = time.monotonic() + duration if duration else None
    link.drain()
    lines = link.collect("stream on")
    fail_on_error(lines, "stream on")
    if on_start is not None:
        on_start()
    try:
        while True:
            if stop_event is not None and stop_event.is_set():
                break
            now = time.monotonic()
            if stop_at is not None and now >= stop_at:
                break
            line = link.read_line(now + 0.1)
            if line is None:
                continue
            if line.startswith("FRAME,"):
                row = parse_frame(line)
                frames.append(row)
                if on_frame is not None:
                    on_frame(row)
            elif line and on_line is not None:
                on_line(line)
    except KeyboardInterrupt:
        if on_interrupted is not None:
            on_interrupted()
    finally:
        try:
            link.send("stream off")
        except Exception:
            pass
    return frames


# ---------------------------------------------------------------------------
# Commands
# ---------------------------------------------------------------------------


def cmd_list(_args: argparse.Namespace) -> int:
    ports = list(list_ports.comports())
    if not ports:
        print("no serial ports found")
        return 1
    for port in ports:
        print(f"{port.device:8s} {port.description}")
    return 0


def cmd_info(args: argparse.Namespace) -> int:
    link = open_link(args)
    try:
        print_lines(link.collect("status", idle_s=0.3))
    finally:
        link.close()
    return 0


def cmd_selftest(args: argparse.Namespace) -> int:
    link = open_link(args)
    try:
        lines = link.collect("test", idle_s=0.3, total_s=10.0)
        print_lines(lines)
        result = next((ln for ln in lines if ln.startswith("TEST ")), None)
        if result is None:
            print("no TEST reply received")
            return 1
        return 0 if "FAIL" not in result else 1
    finally:
        link.close()


def cmd_capture(args: argparse.Namespace) -> int:
    count = args.count
    out = Path(args.out)
    link = open_link(args)
    frames: list[dict] = []
    try:
        frames = capture_frames(
            link, count, args.timeout,
            on_frame=lambda row: print(
                f"seq={row['seq']:>4} pos={row['motor_pos']:>5} "
                f"score={row['score']:.3f}"
            ),
        )
    finally:
        link.close()

    if not frames:
        print("no frames received")
        return 1
    save_frames_csv(out, frames)
    print(f"wrote {len(frames)} frame(s) to {out}")
    return 0 if len(frames) == count else 2


def cmd_sweep(args: argparse.Namespace) -> int:
    out = Path(args.out)
    summary_path = Path(args.summary) if args.summary else out.with_suffix(".json")
    link = open_link(args)
    try:
        def on_event(kind, payload):
            if kind == "start":
                info = payload
                print(f"sweep {info['scan_min']}..{info['scan_max']} "
                      f"coarse={info['coarse_step']} "
                      f"fine={info['fine_step']} "
                      f"metric={info['metric']}")
            elif kind == "point":
                point = payload
                print(f"{point['phase']:<6} {point['index']:>2}/{point['total']:<2} "
                      f"pos={point['position']:>5} score={point['score']:.3f}")

        result = execute_sweep(link, args, args.timeout, on_event=on_event)
    finally:
        link.close()

    start_info = result["start"]
    summary = result["summary"]
    points = result["points"]
    save_sweep_outputs(out, summary_path, start_info, points, summary)

    print(f"wrote {len(points)} point(s) to {out}")
    print(f"wrote summary to {summary_path}")
    if summary:
        print(f"best pos={summary['best_position']} "
              f"score={summary['best_score']:.3f} "
              f"(coarse best {summary['coarse_best_position']}, "
              f"{summary['elapsed_ms']} ms)")
    return 0


def cmd_dump(args: argparse.Namespace) -> int:
    out = Path(args.out)
    link = open_link(args)
    try:
        info = dump_frame(link, args.timeout)
    finally:
        link.close()

    trailer = info["trailer"]
    if trailer is None or not trailer.startswith("DUMP,DONE"):
        print(f"warning: unexpected trailer {trailer!r}", file=sys.stderr)
    write_pgm(out, info["width"], info["height"], info["pixels"])
    print(f"wrote {info['width']}x{info['height']} luma image to {out}")
    return 0


def cmd_monitor(args: argparse.Namespace) -> int:
    out = Path(args.out)
    link = open_link(args)
    frames: list[dict] = []
    try:
        frames = stream_frames(
            link, args.duration,
            on_frame=lambda row: print(
                f"seq={row['seq']:>4} pos={row['motor_pos']:>5} "
                f"score={row['score']:.3f}"
            ),
            on_line=lambda line: print(line),
            on_start=lambda: print("streaming; press Ctrl+C to stop"),
            on_interrupted=lambda: print("\nstopping"),
        )
    finally:
        link.close()

    if frames:
        save_frames_csv(out, frames)
        print(f"wrote {len(frames)} frame(s) to {out}")
    return 0


# ---------------------------------------------------------------------------
# Argument parsing
# ---------------------------------------------------------------------------


def add_common(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--port", help="serial port, e.g. COM5 (default: auto)")
    parser.add_argument("--baud", type=int, default=BAUD_DEFAULT,
                        help=f"baud rate (default: {BAUD_DEFAULT})")
    parser.add_argument("--timeout", type=float, default=300.0,
                        help="overall reply timeout in seconds (default: 300)")
    parser.add_argument("--raw-log", help="also write every console line here")


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        description="Capture frames, PGM dumps and autofocus sweeps from the "
                    "NUCLEO-H753ZI BT.656 firmware.",
    )
    parser.add_argument("--list", action="store_true",
                        help="list serial ports and exit")
    sub = parser.add_subparsers(dest="command")

    info = sub.add_parser("info", help="print the firmware STATUS lines")
    add_common(info)
    info.set_defaults(func=cmd_info)

    selftest = sub.add_parser("selftest", help="run the on-target self-tests")
    add_common(selftest)
    selftest.set_defaults(func=cmd_selftest)

    capture = sub.add_parser("capture", help="capture N fields as CSV")
    add_common(capture)
    capture.add_argument("--count", type=int, default=1,
                         help="number of fields, 1..20 (default: 1)")
    capture.add_argument("--out", default="frames.csv",
                         help="output CSV (default: frames.csv)")
    capture.set_defaults(func=cmd_capture)

    sweep = sub.add_parser("sweep", help="run one autofocus sweep")
    add_common(sweep)
    sweep.add_argument("--out", default="af_points.csv",
                       help="point CSV (default: af_points.csv)")
    sweep.add_argument("--summary", help="summary JSON path")
    sweep.add_argument("--sim", action="store_true",
                       help="switch to the synthetic score source first")
    sweep.add_argument("--metric", choices=("tenengrad", "laplacian"))
    sweep.add_argument("--scan", nargs=2, type=int, metavar=("MIN", "MAX"))
    sweep.add_argument("--steps", nargs=2, type=int, metavar=("COARSE", "FINE"))
    sweep.add_argument("--settle", type=int, help="settle delay in ms")
    sweep.add_argument("--avg", type=int, help="frames averaged per point")
    sweep.add_argument("--retries", type=int,
                       help="capture retries per point (0..10)")
    sweep.add_argument("--simfocus", type=int, help="synthetic in-focus position")
    sweep.add_argument("--simnoise", type=int, help="synthetic noise in percent")
    sweep.set_defaults(func=cmd_sweep)

    dump = sub.add_parser("dump", help="download the last field as binary PGM")
    add_common(dump)
    dump.add_argument("--out", default="frame.pgm",
                      help="output PGM (default: frame.pgm)")
    dump.set_defaults(func=cmd_dump)

    monitor = sub.add_parser("monitor", help="log periodic FRAME telemetry")
    add_common(monitor)
    monitor.add_argument("--out", default="frames.csv",
                         help="output CSV (default: frames.csv)")
    monitor.add_argument("--duration", type=float,
                         help="stop after this many seconds")
    monitor.set_defaults(func=cmd_monitor)

    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    if args.list:
        return cmd_list(args)
    if not getattr(args, "func", None):
        parser.print_help()
        return 1
    try:
        return args.func(args)
    except RuntimeError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1
    except serial.SerialException as exc:
        print(f"serial error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
