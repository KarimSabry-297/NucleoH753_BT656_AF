#!/usr/bin/env python3
"""Desktop GUI for the NUCLEO-H753ZI BT.656 autofocus firmware and host tools.

Launch:
    python Tools/af_gui.py
    python Tools/af_gui.py --port COM5
    python Tools/af_gui.py --port COM5 --baud 921600

Requires Python 3 with tkinter (bundled with the standard Windows Python and
Anaconda installers) and pyserial.  matplotlib is optional and is only needed
for the "Export PNG" button in the Plot tab; the charts shown in the GUI are
drawn with tkinter itself.  The CLI tools af_capture.py and af_plot.py remain
available and share their protocol/parsing code with this GUI.
"""

from __future__ import annotations

import argparse
import base64
import math
import queue
import struct
import sys
import tempfile
import threading
import time
import zlib
from pathlib import Path
import tkinter as tk
from tkinter import filedialog, ttk

TOOLS_DIR = Path(__file__).resolve().parent
if str(TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(TOOLS_DIR))

import af_capture as cap  # noqa: E402
import af_plot as plot  # noqa: E402

APP_NAME = "NUCLEO-H753ZI BT.656 Autofocus Console"
APP_VERSION = "1.0.0"
COMMAND_TIMEOUT_S = 300.0


def resource_path(name: str) -> Path:
    """Locate a bundled resource in source runs and PyInstaller builds."""
    bundle_dir = getattr(sys, "_MEIPASS", None)
    base = Path(bundle_dir) if bundle_dir else TOOLS_DIR
    return base / name


def _print_stderr(message: str) -> None:
    """Print only when a stderr stream exists (windowed builds have none)."""
    if sys.stderr is not None:
        print(message, file=sys.stderr)


# ---------------------------------------------------------------------------
# Image helpers (Pillow-free PGM preview and PNG export)
# ---------------------------------------------------------------------------


def encode_gray_png(width: int, height: int, pixels: bytes) -> bytes:
    """Encode 8-bit grayscale pixels as PNG bytes (no Pillow required)."""
    if width <= 0 or height <= 0:
        raise ValueError("PNG dimensions must be positive")
    if len(pixels) != width * height:
        raise ValueError("pixel buffer does not match width*height")
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * width:(y + 1) * width])

    def chunk(tag: bytes, data: bytes) -> bytes:
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
            + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def fit_size(width: int, height: int, max_width: int,
             max_height: int) -> tuple[int, int]:
    if width <= 0 or height <= 0:
        return 1, 1
    max_width = max(1, max_width)
    max_height = max(1, max_height)
    if width <= max_width and height <= max_height:
        return width, height
    scale = min(max_width / width, max_height / height)
    return max(1, int(round(width * scale))), max(1, int(round(height * scale)))


def resize_gray(width: int, height: int, pixels: bytes, new_w: int,
                new_h: int) -> bytes:
    """Resize an 8-bit grayscale image with simple box averaging."""
    if new_w == width and new_h == height:
        return pixels
    new_w = max(1, new_w)
    new_h = max(1, new_h)
    columns: list[tuple[int, int]] = []
    for nx in range(new_w):
        x0 = nx * width // new_w
        x1 = min(width, max(x0 + 1, (nx + 1) * width // new_w))
        columns.append((x0, x1))
    out = bytearray(new_w * new_h)
    for ny in range(new_h):
        y0 = ny * height // new_h
        y1 = min(height, max(y0 + 1, (ny + 1) * height // new_h))
        base = ny * new_w
        for nx, (x0, x1) in enumerate(columns):
            total = 0
            count = 0
            for sy in range(y0, y1):
                offset = sy * width
                for sx in range(x0, x1):
                    total += pixels[offset + sx]
                count += x1 - x0
            out[base + nx] = total // max(1, count)
    return bytes(out)


# ---------------------------------------------------------------------------
# Canvas focus-score chart
# ---------------------------------------------------------------------------


def _fmt_tick(value: float) -> str:
    if value == 0:
        return "0"
    if abs(value) >= 1000:
        return f"{value:.0f}"
    if abs(value) >= 10:
        return f"{value:.1f}"
    if abs(value) >= 1:
        return f"{value:.2f}"
    return f"{value:.3g}"


class ScoreChart(ttk.Frame):
    """Score-vs-position/sequence chart drawn directly on a tk.Canvas."""

    def __init__(self, master, height: int = 280,
                 empty_text: str = "No data yet"):
        super().__init__(master)
        self.canvas = tk.Canvas(self, height=height, background="#ffffff",
                                highlightthickness=1,
                                highlightbackground="#c8c8c8")
        self.canvas.pack(fill="both", expand=True)
        self.canvas.bind("<Configure>", lambda _event: self._redraw())
        self.series: list[dict] = []
        self.title = ""
        self.x_label = "motor position"
        self.best: tuple[float, float, str] | None = None
        self.peak: float | None = None
        self.empty_text = empty_text
        self._redraw()

    def clear(self, message: str | None = None) -> None:
        if message is not None:
            self.empty_text = message
        self.series = []
        self.title = ""
        self.best = None
        self.peak = None
        self._redraw()

    def set_data(self, series: list[dict], *, title: str = "",
                 x_label: str = "motor position",
                 best: tuple[float, float, str] | None = None,
                 peak: float | None = None,
                 empty_text: str | None = None) -> None:
        if empty_text is not None:
            self.empty_text = empty_text
        self.series = [dict(item) for item in series if item.get("positions")]
        self.title = title
        self.x_label = x_label
        self.best = best
        self.peak = peak
        self._redraw()

    def _redraw(self) -> None:
        canvas = self.canvas
        canvas.delete("all")
        width = max(240, canvas.winfo_width())
        height = max(150, canvas.winfo_height())
        if not self.series:
            canvas.create_text(width / 2, height / 2, text=self.empty_text,
                               fill="#888888", width=max(120, width - 40),
                               justify="center")
            return

        left, right, top, bottom = 82, 20, 40, 46
        plot_w = max(30, width - left - right)
        plot_h = max(30, height - top - bottom)

        xs = [float(x) for s in self.series for x in s["positions"]]
        ys = [float(y) for s in self.series for y in s["scores"]]
        min_x, max_x = min(xs), max(xs)
        if max_x <= min_x:
            max_x = min_x + 1.0
        min_y, max_y = min(ys), max(ys)
        use_log = min_y > 0.0 and (max_y / min_y) >= 8.0
        if use_log:
            lo = math.log10(min_y)
            hi = math.log10(max_y)
            if hi - lo < 1e-9:
                hi = lo + 1.0
        else:
            lo = min_y
            hi = max_y
            if hi - lo < 1e-9:
                hi = lo + 1.0

        def x_pix(value: float) -> float:
            return left + (value - min_x) / (max_x - min_x) * plot_w

        def y_pix(value: float) -> float:
            if use_log:
                frac = (math.log10(max(value, min_y)) - lo) / (hi - lo)
            else:
                frac = (value - lo) / (hi - lo)
            frac = max(0.0, min(1.0, frac))
            return top + (1.0 - frac) * plot_h

        # Grid and tick labels.
        for i in range(5):
            frac = i / 4.0
            y = top + (1.0 - frac) * plot_h
            value = 10 ** (lo + frac * (hi - lo)) if use_log \
                else lo + frac * (hi - lo)
            canvas.create_line(left, y, left + plot_w, y, fill="#e6e6e6")
            canvas.create_text(left - 8, y, text=_fmt_tick(value), anchor="e",
                               fill="#444444", font=("TkDefaultFont", 8))
            x = left + frac * plot_w
            xval = min_x + frac * (max_x - min_x)
            canvas.create_line(x, top, x, top + plot_h, fill="#f0f0f0")
            canvas.create_text(x, top + plot_h + 8,
                               text=f"{xval:.0f}" if abs(xval) >= 1 else f"{xval:.2g}",
                               anchor="n", fill="#444444",
                               font=("TkDefaultFont", 8))

        canvas.create_line(left, top, left, top + plot_h, fill="#888888")
        canvas.create_line(left, top + plot_h, left + plot_w, top + plot_h,
                           fill="#888888")

        title = self.title or "Focus score"
        canvas.create_text(width / 2, 12, text=title, anchor="n",
                           fill="#111111", font=("TkDefaultFont", 10, "bold"))
        y_text = "focus score (log)" if use_log else "focus score"
        canvas.create_text(14, top + plot_h / 2, text=y_text, angle=90,
                           fill="#333333")
        canvas.create_text(left + plot_w / 2, height - 12, text=self.x_label,
                           fill="#333333")

        # Parabolic peak guide line.
        if self.peak is not None and min_x <= self.peak <= max_x:
            px = x_pix(self.peak)
            canvas.create_line(px, top, px, top + plot_h, fill="#d62728",
                               dash=(3, 3))
            anchor = "w" if px < left + plot_w * 0.7 else "e"
            offset = 4 if anchor == "w" else -4
            canvas.create_text(px + offset, top + 4,
                               text=f"peak {self.peak:.1f}", anchor="nw" if anchor == "w" else "ne",
                               fill="#d62728", font=("TkDefaultFont", 8))

        # Series lines and markers.
        for item in self.series:
            color = item.get("color", "#1f77b4")
            marker = item.get("marker", "o")
            pairs = sorted(zip(item["positions"], item["scores"]),
                           key=lambda pair: pair[0])
            coords = [coord for xv, yv in pairs
                      for coord in (x_pix(float(xv)), y_pix(float(yv)))]
            if len(pairs) >= 2:
                canvas.create_line(*coords, fill=color, width=1.6)
            for xv, yv in pairs:
                cx, cy = x_pix(float(xv)), y_pix(float(yv))
                if marker == "s":
                    canvas.create_rectangle(cx - 3, cy - 3, cx + 3, cy + 3,
                                            fill=color, outline=color)
                else:
                    canvas.create_oval(cx - 3, cy - 3, cx + 3, cy + 3,
                                       fill=color, outline=color)

        # Highlight the best measured point.
        if self.best is not None:
            bx, by = x_pix(self.best[0]), y_pix(self.best[1])
            canvas.create_oval(bx - 7, by - 7, bx + 7, by + 7, outline="#d62728",
                               width=2)
            canvas.create_oval(bx - 2, by - 2, bx + 2, by + 2, fill="#d62728",
                               outline="#d62728")

        # Legend in the upper-right corner of the plot area.
        entries: list[tuple[str, str, str]] = []
        for item in self.series:
            entries.append(("line", item.get("color", "#1f77b4"),
                            item.get("label", "score")))
        if self.best is not None:
            entries.append(("ring", "#d62728", self.best[2]))
        if self.peak is not None:
            entries.append(("dash", "#d62728", f"parabolic peak ({self.peak:.1f})"))
        if entries:
            line_h = 16
            text_w = max(len(label) for _, _, label in entries) * 6 + 46
            box_w = text_w + 20
            box_h = 10 + len(entries) * line_h
            lx = left + plot_w - box_w - 6
            ly = top + 6
            canvas.create_rectangle(lx, ly, lx + box_w, ly + box_h,
                                    fill="#ffffff", outline="#cfcfcf")
            for index, (kind, color, label) in enumerate(entries):
                cy = ly + 8 + index * line_h
                sx = lx + 8
                if kind == "ring":
                    canvas.create_oval(sx + 2, cy + 1, sx + 10, cy + 9,
                                       outline=color, width=2)
                elif kind == "dash":
                    canvas.create_line(sx, cy + 5, sx + 14, cy + 5, fill=color,
                                       dash=(3, 2))
                else:
                    canvas.create_line(sx, cy + 5, sx + 14, cy + 5, fill=color,
                                       width=2)
                    canvas.create_oval(sx + 5, cy + 2, sx + 9, cy + 6,
                                       fill=color, outline=color)
                canvas.create_text(sx + 20, cy + 5, text=label, anchor="w",
                                   fill="#222222",
                                   font=("TkDefaultFont", 8))


class AfGui:
    """Main window: connection bar, action tabs, live log and status bar."""

    def __init__(self, root: tk.Tk, port: str | None = None,
                 baud: int = cap.BAUD_DEFAULT):
        self.root = root
        root.title(f"{APP_NAME} v{APP_VERSION}")
        screen_w = root.winfo_screenwidth()
        screen_h = root.winfo_screenheight()
        width = min(1020, max(900, screen_w - 40))
        height = min(780, max(650, screen_h - 100))
        root.geometry(f"{width}x{height}")
        root.minsize(min(900, width), min(680, height))
        icon_path = resource_path("af_gui.ico")
        if icon_path.exists():
            try:
                root.iconbitmap(default=str(icon_path))
            except tk.TclError:
                pass

        self.q: queue.Queue = queue.Queue()
        self.busy = False
        self.job_kind: str | None = None
        self.stop_event: threading.Event | None = None
        self.busy_buttons: list[ttk.Button] = []

        self.port_desc: dict[str, str] = {}
        self.port_var = tk.StringVar()
        self.baud_var = tk.StringVar(value=str(baud))
        self.port_info_var = tk.StringVar()
        self.status_var = tk.StringVar(value="Ready")

        self._preview_raw: tuple[int, int, bytes] | None = None
        self._preview_photo = None
        self._preview_after: str | None = None
        self._poll_after: str | None = None
        self._plot_state: dict | None = None
        self.last_capture_out: str | None = None
        self.last_sweep_out: str | None = None
        self.last_monitor_out: str | None = None

        self._build_connection_bar()
        self._build_status_bar()
        self.notebook = ttk.Notebook(root)
        self.notebook.pack(fill="both", expand=True, padx=8, pady=(4, 4))
        self._build_capture_tab()
        self._build_sweep_tab()
        self._build_dump_tab()
        self._build_monitor_tab()
        self._build_plot_tab()
        self._build_console_tab()

        self._refresh_ports(select=port)
        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self._poll_after = self.root.after(50, self._poll_queue)

        self._append_log(f"{APP_NAME} v{APP_VERSION} ready.")
        ports = list(self.port_combo["values"])
        if ports:
            self._append_log("serial ports: " + ", ".join(
                f"{name} ({self.port_desc.get(name, '')})" for name in ports))
        else:
            self._append_log("No serial ports detected — connect the board's "
                             "ST-LINK USB cable, then press Refresh.")
        self._append_log("No camera attached? Pick source 'sim' in the Sweep "
                         "tab and press Start Sweep.")

    # -- window layout ------------------------------------------------------

    def _build_connection_bar(self) -> None:
        bar = ttk.Frame(self.root, padding=(8, 8, 8, 2))
        bar.pack(fill="x")
        ttk.Label(bar, text="Port:").grid(row=0, column=0, sticky="w")
        self.port_combo = ttk.Combobox(bar, textvariable=self.port_var,
                                       width=10, values=[])
        self.port_combo.grid(row=0, column=1, padx=(4, 4), sticky="w")
        self.port_combo.bind("<<ComboboxSelected>>",
                             lambda _e: self._update_port_info())
        self.port_combo.bind("<FocusOut>",
                             lambda _e: self._update_port_info())
        ttk.Button(bar, text="Refresh", width=8,
                   command=self._on_refresh_ports).grid(row=0, column=2,
                                                        padx=(0, 12))
        ttk.Label(bar, text="Baud:").grid(row=0, column=3, sticky="w")
        ttk.Entry(bar, textvariable=self.baud_var, width=9).grid(
            row=0, column=4, padx=(4, 12), sticky="w")
        self.status_btn = ttk.Button(bar, text="Status", width=9,
                                     command=self._on_status)
        self.status_btn.grid(row=0, column=5, padx=(0, 4))
        self.selftest_btn = ttk.Button(bar, text="Self-test", width=9,
                                       command=self._on_selftest)
        self.selftest_btn.grid(row=0, column=6, padx=(0, 4))
        self._register_busy_buttons(self.status_btn, self.selftest_btn)
        ttk.Label(bar, textvariable=self.port_info_var,
                  foreground="#555555").grid(row=1, column=0, columnspan=7,
                                             sticky="w", pady=(4, 0))

    def _build_status_bar(self) -> None:
        bar = ttk.Frame(self.root, padding=(8, 2, 8, 6))
        bar.pack(fill="x", side="bottom")
        self.status_label = ttk.Label(bar, textvariable=self.status_var,
                                      anchor="w")
        self.status_label.pack(fill="x")

    def _register_busy_buttons(self, *buttons: ttk.Button) -> None:
        self.busy_buttons.extend(buttons)

    # -- port / log / status helpers ---------------------------------------

    def _refresh_ports(self, select: str | None = None) -> None:
        ports = list(cap.list_ports.comports())
        self.port_desc = {p.device: p.description for p in ports}
        self.port_combo["values"] = [p.device for p in ports]
        current = select if select is not None else self.port_var.get().strip()
        if not current:
            current = cap.find_default_port() or ""
        self.port_var.set(current)
        self._update_port_info()

    def _update_port_info(self) -> None:
        port = self.port_var.get().strip()
        count = len(self.port_combo["values"])
        if not port:
            if count:
                self.port_info_var.set(
                    f"{count} serial port(s) detected; select one or type a "
                    "port name."
                )
            else:
                self.port_info_var.set("No serial ports detected — connect the "
                                       "board's ST-LINK USB cable.")
        elif port in self.port_desc:
            self.port_info_var.set(f"Selected {port}: {self.port_desc[port]}")
        elif count:
            self.port_info_var.set(
                f"Using {port} (not currently listed; {count} port(s) detected)"
            )
        else:
            self.port_info_var.set(f"Using {port} (no serial ports detected)")

    def _on_refresh_ports(self) -> None:
        self._refresh_ports()
        names = list(self.port_combo["values"])
        self._append_log("ports refreshed: " + (", ".join(names) or "none detected"))

    def _append_log(self, text: str) -> None:
        if not str(text) or not hasattr(self, "log_text"):
            return
        stamp = time.strftime("%H:%M:%S")
        self.log_text.configure(state="normal")
        for line in str(text).splitlines():
            self.log_text.insert("end", f"[{stamp}] {line}\n")
        self.log_text.see("end")
        self.log_text.configure(state="disabled")

    def _set_status(self, text: str, level: str = "info") -> None:
        colors = {
            "info": "#222222",
            "ok": "#146c2e",
            "error": "#b00020",
            "busy": "#8a5a00",
        }
        self.status_var.set(text)
        if hasattr(self, "status_label"):
            self.status_label.configure(foreground=colors.get(level, "#222222"))

    def _report_error(self, message: str) -> None:
        self._append_log("ERROR: " + message)
        self._set_status(message, "error")

    # -- connection and job helpers ----------------------------------------

    def _connection_params(self) -> tuple[str | None, int]:
        port = self.port_var.get().strip() or None
        text = self.baud_var.get().strip()
        try:
            baud = int(text)
        except ValueError as exc:
            raise ValueError(
                f"baud rate must be an integer (got {text!r})"
            ) from exc
        if baud <= 0:
            raise ValueError("baud rate must be positive")
        return port, baud

    def _open_link(self, port: str | None, baud: int) -> cap.Link:
        chosen = cap.resolve_port(port)
        return cap.Link(chosen, baud)

    def _start_job(self, kind: str, worker, stoppable: bool = False) -> bool:
        if self.busy:
            self._set_status(
                "Another operation is still running; wait for it to finish "
                "or press Stop.", "error")
            return False
        self.busy = True
        self.job_kind = kind
        self.stop_event = threading.Event() if stoppable else None
        for button in self.busy_buttons:
            button.state(["disabled"])
        if kind == "sweep":
            self.sweep_stop_btn.state(["!disabled"])
        elif kind == "monitor":
            self.mon_stop_btn.state(["!disabled"])
        self._set_status(f"Busy: {kind}...", "busy")

        def runner() -> None:
            try:
                worker()
            except Exception as exc:  # noqa: BLE001 - report any failure
                message = str(exc) or exc.__class__.__name__
                self.q.put(("error", message))
            finally:
                self.q.put(("job_end", kind))

        threading.Thread(target=runner, daemon=True,
                         name=f"af-{kind}").start()
        return True

    def _poll_queue(self) -> None:
        try:
            while True:
                kind, payload = self.q.get_nowait()
                self._handle_event(kind, payload)
        except queue.Empty:
            pass
        try:
            self._poll_after = self.root.after(50, self._poll_queue)
        except tk.TclError:
            self._poll_after = None

    def _on_close(self) -> None:
        if self.stop_event is not None:
            self.stop_event.set()
        for progress in (getattr(self, "sweep_progress", None),
                         getattr(self, "mon_progress", None)):
            if progress is not None:
                try:
                    progress.stop()
                except tk.TclError:
                    pass
        for after_id in (self._poll_after, self._preview_after):
            if after_id is not None:
                try:
                    self.root.after_cancel(after_id)
                except tk.TclError:
                    pass
        self._poll_after = None
        self._preview_after = None
        try:
            self.root.destroy()
        except tk.TclError:
            pass

    # -- small shared widgets ----------------------------------------------

    def _ask_save_path(self, var: tk.StringVar, title: str,
                       defaultextension: str, filetypes) -> None:
        path = filedialog.asksaveasfilename(
            parent=self.root, title=title,
            initialfile=var.get().strip() or None,
            defaultextension=defaultextension, filetypes=filetypes)
        if path:
            var.set(path)

    def _make_tree(self, parent, columns, headings, widths=None, height=7):
        frame = ttk.Frame(parent)
        tree = ttk.Treeview(frame, columns=columns, show="headings",
                            height=height, selectmode="browse")
        for column in columns:
            tree.heading(column, text=headings[column])
            tree.column(column, width=(widths or {}).get(column, 80),
                        anchor="center", stretch=True)
        scroll = ttk.Scrollbar(frame, orient="vertical", command=tree.yview)
        tree.configure(yscrollcommand=scroll.set)
        tree.pack(side="left", fill="both", expand=True)
        scroll.pack(side="right", fill="y")
        return frame, tree

    @staticmethod
    def _clear_tree(tree: ttk.Treeview) -> None:
        for item in tree.get_children():
            tree.delete(item)

    # -- Capture tab --------------------------------------------------------

    def _build_capture_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.notebook.add(tab, text="Capture")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(2, weight=1)

        controls = ttk.Frame(tab)
        controls.grid(row=0, column=0, sticky="ew")
        controls.columnconfigure(3, weight=1)
        ttk.Label(controls, text="Fields:").grid(row=0, column=0, sticky="w")
        self.cap_count_var = tk.StringVar(value="10")
        ttk.Spinbox(controls, from_=1, to=20, width=5,
                    textvariable=self.cap_count_var).grid(
            row=0, column=1, padx=(4, 12), sticky="w")
        ttk.Label(controls, text="Output CSV:").grid(row=0, column=2, sticky="w")
        self.cap_out_var = tk.StringVar(value="frames.csv")
        ttk.Entry(controls, textvariable=self.cap_out_var).grid(
            row=0, column=3, sticky="ew", padx=(4, 4))
        ttk.Button(controls, text="Browse...", width=9,
                   command=self._browse_capture_out).grid(
            row=0, column=4, padx=(0, 8))
        self.cap_start_btn = ttk.Button(controls, text="Capture",
                                        command=self._on_capture)
        self.cap_start_btn.grid(row=0, column=5)
        self._register_busy_buttons(self.cap_start_btn)

        progress_row = ttk.Frame(tab)
        progress_row.grid(row=1, column=0, sticky="ew", pady=(8, 6))
        progress_row.columnconfigure(1, weight=1)
        self.cap_progress = ttk.Progressbar(progress_row, mode="determinate",
                                            maximum=1, value=0, length=240)
        self.cap_progress.grid(row=0, column=0, sticky="w", padx=(0, 8))
        self.cap_status_var = tk.StringVar(value="Idle")
        ttk.Label(progress_row, textvariable=self.cap_status_var).grid(
            row=0, column=1, sticky="w")

        tree_frame, self.cap_tree = self._make_tree(
            tab,
            ("seq", "pos", "score", "source", "metric", "mean_luma", "std_luma"),
            {"seq": "Seq", "pos": "Motor pos", "score": "Score",
             "source": "Source", "metric": "Metric",
             "mean_luma": "Mean luma", "std_luma": "Std luma"},
            widths={"seq": 55, "pos": 80, "score": 95, "source": 70,
                    "metric": 85, "mean_luma": 85, "std_luma": 80},
            height=10)
        tree_frame.grid(row=2, column=0, sticky="nsew")

        bottom = ttk.Frame(tab)
        bottom.grid(row=3, column=0, sticky="ew", pady=(8, 0))
        self.cap_plot_btn = ttk.Button(bottom, text="View CSV in Plot tab",
                                       command=self._on_capture_plot,
                                       state="disabled")
        self.cap_plot_btn.pack(side="left")
        ttk.Label(bottom, text="Runs 'cap N' and writes the FRAME records to CSV.",
                  foreground="#555555").pack(side="left", padx=(10, 0))

    def _browse_capture_out(self) -> None:
        self._ask_save_path(self.cap_out_var, "Capture CSV", ".csv",
                            [("CSV files", "*.csv"), ("All files", "*.*")])

    def _on_capture(self) -> None:
        try:
            port, baud = self._connection_params()
            count = int(self.cap_count_var.get().strip())
            out_text = self.cap_out_var.get().strip()
            if not out_text:
                raise ValueError("output CSV path is required")
            if not 1 <= count <= 20:
                raise ValueError("field count must be between 1 and 20")
        except ValueError as exc:
            self._report_error(str(exc))
            return
        out = Path(out_text)
        self._clear_tree(self.cap_tree)
        self.cap_progress.configure(maximum=count, value=0)
        self.cap_status_var.set(f"0/{count} frames")
        self.cap_plot_btn.state(["disabled"])
        self.last_capture_out = None
        q = self.q

        def worker() -> None:
            link = self._open_link(port, baud)
            try:
                q.put(("log", f"> cap {count}"))
                frames = cap.capture_frames(
                    link, count, COMMAND_TIMEOUT_S,
                    on_frame=lambda row: q.put(("cap_frame", row)),
                    on_line=lambda line: q.put(("log", line)),
                )
            finally:
                link.close()
            if not frames:
                raise RuntimeError("no frames received")
            cap.save_frames_csv(out, frames)
            q.put(("log", f"wrote {len(frames)} frame(s) to {out}"))
            q.put(("cap_finished", {"frames": frames, "out": str(out),
                                    "count": count}))

        self._start_job("capture", worker)

    def _handle_cap_frame(self, row: dict) -> None:
        self.cap_tree.insert("", "end", values=(
            row["seq"], row["motor_pos"], f"{row['score']:.3f}",
            row["source"], row["metric"],
            f"{row['mean_luma']:.2f}", f"{row['std_luma']:.2f}"))
        current = int(float(self.cap_progress["value"])) + 1
        maximum = int(float(self.cap_progress["maximum"]))
        self.cap_progress.configure(value=current)
        self.cap_status_var.set(
            f"{current}/{maximum} frames — seq {row['seq']}, "
            f"pos {row['motor_pos']}, score {row['score']:.3f}")

    def _handle_cap_finished(self, payload: dict) -> None:
        frames = payload["frames"]
        wanted = payload["count"]
        out = payload["out"]
        self.last_capture_out = out
        self.cap_plot_btn.state(["!disabled"])
        complete = len(frames) == wanted
        text = f"Captured {len(frames)}/{wanted} frame(s) -> {out}"
        self.cap_status_var.set(text)
        if complete:
            self._set_status(text, "ok")
        else:
            self._append_log("warning: capture was incomplete")
            self._set_status(text + " (incomplete)", "error")

    def _on_capture_plot(self) -> None:
        if self.last_capture_out:
            self._load_plot_file(Path(self.last_capture_out))
        else:
            self._report_error("capture a CSV first")

    # -- Autofocus Sweep tab ------------------------------------------------

    def _build_sweep_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.notebook.add(tab, text="Autofocus Sweep")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(3, weight=1)

        settings = ttk.LabelFrame(tab, text="Sweep configuration",
                                  padding=(8, 4, 8, 6))
        settings.grid(row=0, column=0, sticky="ew")
        self.sweep_configure_var = tk.BooleanVar(value=True)
        ttk.Checkbutton(
            settings,
            text="Send these settings before starting (otherwise use the "
                 "firmware's current settings)",
            variable=self.sweep_configure_var,
            command=self._update_sweep_config_state,
        ).grid(row=0, column=0, columnspan=12, sticky="w", pady=(0, 4))

        self.sweep_source_var = tk.StringVar(value="camera")
        self.sweep_metric_var = tk.StringVar(value="tenengrad")
        self.sweep_scan_min_var = tk.StringVar(value="0")
        self.sweep_scan_max_var = tk.StringVar(value="1000")
        self.sweep_coarse_var = tk.StringVar(value="100")
        self.sweep_fine_var = tk.StringVar(value="20")
        self.sweep_settle_var = tk.StringVar(value="40")
        self.sweep_avg_var = tk.StringVar(value="3")
        self.sweep_retries_var = tk.StringVar(value="2")
        self.sweep_simfocus_var = tk.StringVar(value="500")
        self.sweep_simnoise_var = tk.StringVar(value="1")

        self.sweep_cfg_widgets: list = []
        self.sweep_sim_widgets: list = []

        def add_label(row, col, text):
            ttk.Label(settings, text=text).grid(row=row, column=col,
                                                sticky="w", padx=(0, 3),
                                                pady=2)

        # Row 1: source, metric, scan range, steps.
        add_label(1, 0, "Source:")
        self.sweep_source_combo = ttk.Combobox(
            settings, textvariable=self.sweep_source_var, width=8,
            values=("camera", "sim"), state="readonly")
        self.sweep_source_combo.grid(row=1, column=1, sticky="w", padx=(0, 14))
        self.sweep_source_combo.bind("<<ComboboxSelected>>",
                                     lambda _e: self._update_sweep_config_state())
        self.sweep_cfg_widgets.append(self.sweep_source_combo)

        add_label(1, 2, "Metric:")
        self.sweep_metric_combo = ttk.Combobox(
            settings, textvariable=self.sweep_metric_var, width=10,
            values=("tenengrad", "laplacian"), state="readonly")
        self.sweep_metric_combo.grid(row=1, column=3, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(self.sweep_metric_combo)

        add_label(1, 4, "Scan min:")
        w = ttk.Entry(settings, textvariable=self.sweep_scan_min_var, width=8)
        w.grid(row=1, column=5, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(1, 6, "Scan max:")
        w = ttk.Entry(settings, textvariable=self.sweep_scan_max_var, width=8)
        w.grid(row=1, column=7, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(1, 8, "Coarse step:")
        w = ttk.Entry(settings, textvariable=self.sweep_coarse_var, width=8)
        w.grid(row=1, column=9, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(1, 10, "Fine step:")
        w = ttk.Entry(settings, textvariable=self.sweep_fine_var, width=8)
        w.grid(row=1, column=11, sticky="w")
        self.sweep_cfg_widgets.append(w)

        # Row 2: settle, averaging, retries and synthetic-source settings.
        add_label(2, 0, "Settle (ms):")
        w = ttk.Spinbox(settings, from_=0, to=60000, width=8,
                        textvariable=self.sweep_settle_var)
        w.grid(row=2, column=1, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(2, 2, "Avg frames:")
        w = ttk.Spinbox(settings, from_=1, to=32, width=8,
                        textvariable=self.sweep_avg_var)
        w.grid(row=2, column=3, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(2, 4, "Retries:")
        w = ttk.Spinbox(settings, from_=0, to=10, width=8,
                        textvariable=self.sweep_retries_var)
        w.grid(row=2, column=5, sticky="w", padx=(0, 14))
        self.sweep_cfg_widgets.append(w)

        add_label(2, 6, "Sim focus:")
        w = ttk.Entry(settings, textvariable=self.sweep_simfocus_var, width=8)
        w.grid(row=2, column=7, sticky="w", padx=(0, 14))
        self.sweep_sim_widgets.append(w)

        add_label(2, 8, "Sim noise (%):")
        w = ttk.Spinbox(settings, from_=0, to=100, width=8,
                        textvariable=self.sweep_simnoise_var)
        w.grid(row=2, column=9, sticky="w")
        self.sweep_sim_widgets.append(w)

        # Output paths.
        outputs = ttk.Frame(tab)
        outputs.grid(row=1, column=0, sticky="ew", pady=(6, 4))
        outputs.columnconfigure(1, weight=1)
        outputs.columnconfigure(4, weight=1)
        ttk.Label(outputs, text="Points CSV:").grid(row=0, column=0,
                                                    sticky="w")
        self.sweep_out_var = tk.StringVar(value="af_points.csv")
        ttk.Entry(outputs, textvariable=self.sweep_out_var).grid(
            row=0, column=1, sticky="ew", padx=(4, 4))
        ttk.Button(outputs, text="Browse...", width=9,
                   command=self._browse_sweep_out).grid(
            row=0, column=2, padx=(0, 12))
        ttk.Label(outputs, text="Summary JSON:").grid(row=0, column=3,
                                                      sticky="w")
        self.sweep_summary_path_var = tk.StringVar(value="af_points.json")
        ttk.Entry(outputs, textvariable=self.sweep_summary_path_var).grid(
            row=0, column=4, sticky="ew", padx=(4, 4))
        ttk.Button(outputs, text="Browse...", width=9,
                   command=self._browse_sweep_summary).grid(row=0, column=5)

        # Buttons and progress.
        actions = ttk.Frame(tab)
        actions.grid(row=2, column=0, sticky="ew", pady=(2, 6))
        actions.columnconfigure(4, weight=1)
        self.sweep_start_btn = ttk.Button(actions, text="Start Sweep",
                                          command=self._on_sweep_start)
        self.sweep_start_btn.grid(row=0, column=0, padx=(0, 4))
        self.sweep_stop_btn = ttk.Button(actions, text="Stop",
                                         command=self._on_sweep_stop,
                                         state="disabled")
        self.sweep_stop_btn.grid(row=0, column=1, padx=(0, 8))
        self.sweep_plot_btn = ttk.Button(actions, text="View CSV in Plot tab",
                                         command=self._on_sweep_plot,
                                         state="disabled")
        self.sweep_plot_btn.grid(row=0, column=2, padx=(0, 10))
        self._register_busy_buttons(self.sweep_start_btn)
        self.sweep_progress = ttk.Progressbar(actions, mode="indeterminate",
                                              length=130)
        self.sweep_progress.grid(row=0, column=3, padx=(0, 10))
        self.sweep_status_var = tk.StringVar(value="Idle")
        ttk.Label(actions, textvariable=self.sweep_status_var).grid(
            row=0, column=4, sticky="w")

        # Results: point table + summary on the left, live chart on the right.
        results = ttk.Frame(tab)
        results.grid(row=3, column=0, sticky="nsew")
        results.columnconfigure(1, weight=1)
        results.rowconfigure(0, weight=1)
        left = ttk.Frame(results)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        left.columnconfigure(0, weight=1)
        left.rowconfigure(0, weight=1)
        tree_frame, self.sweep_tree = self._make_tree(
            left, ("phase", "index", "position", "score"),
            {"phase": "Phase", "index": "Pt", "position": "Position",
             "score": "Score"},
            widths={"phase": 58, "index": 50, "position": 64, "score": 90},
            height=9)
        tree_frame.grid(row=0, column=0, sticky="nsew")
        self.sweep_result_var = tk.StringVar(
            value="No sweep result yet.\nTip: choose source 'sim' to test "
                  "without a camera.")
        ttk.Label(left, textvariable=self.sweep_result_var, justify="left",
                  wraplength=285, foreground="#333333").grid(
            row=1, column=0, sticky="ew", pady=(6, 0))

        self.sweep_chart = ScoreChart(
            results, height=300,
            empty_text="Run a sweep to see the focus curve, or load an "
                       "existing CSV in the Plot tab.")
        self.sweep_chart.grid(row=0, column=1, sticky="nsew")

        self.sweep_points: list[dict] = []
        self.sweep_start_info: dict = {}
        self._update_sweep_config_state()

    def _update_sweep_config_state(self) -> None:
        enabled = self.sweep_configure_var.get()
        for widget in self.sweep_cfg_widgets:
            if isinstance(widget, ttk.Combobox):
                widget.configure(state="readonly" if enabled else "disabled")
            else:
                widget.state(["!disabled"] if enabled else ["disabled"])
        # The source combobox itself stays enabled (readonly) when enabled.
        if enabled:
            self.sweep_source_combo.configure(state="readonly")
        sim_enabled = enabled and self.sweep_source_var.get() == "sim"
        for widget in self.sweep_sim_widgets:
            widget.state(["!disabled"] if sim_enabled else ["disabled"])

    def _browse_sweep_out(self) -> None:
        self._ask_save_path(self.sweep_out_var, "Autofocus points CSV", ".csv",
                            [("CSV files", "*.csv"), ("All files", "*.*")])

    def _browse_sweep_summary(self) -> None:
        self._ask_save_path(self.sweep_summary_path_var, "Sweep summary JSON",
                            ".json", [("JSON files", "*.json"),
                                      ("All files", "*.*")])

    def _collect_sweep_settings(self) -> argparse.Namespace:
        if not self.sweep_configure_var.get():
            return argparse.Namespace()

        def read_int(var: tk.StringVar, label: str, lo: int | None = None,
                     hi: int | None = None) -> int:
            text = var.get().strip()
            try:
                value = int(text)
            except ValueError as exc:
                raise ValueError(
                    f"{label} must be an integer (got {text!r})"
                ) from exc
            if (lo is not None and value < lo) or (hi is not None and value > hi):
                if lo is not None and hi is not None:
                    need = f"between {lo} and {hi}"
                elif lo is not None:
                    need = f">= {lo}"
                else:
                    need = f"<= {hi}"
                raise ValueError(f"{label} must be {need} (got {value})")
            return value

        source = self.sweep_source_var.get()
        scan_min = read_int(self.sweep_scan_min_var, "scan min")
        scan_max = read_int(self.sweep_scan_max_var, "scan max")
        if scan_max <= scan_min:
            raise ValueError("scan max must be greater than scan min")
        coarse = read_int(self.sweep_coarse_var, "coarse step", 1)
        fine = read_int(self.sweep_fine_var, "fine step", 1)
        settle = read_int(self.sweep_settle_var, "settle", 0, 60000)
        avg = read_int(self.sweep_avg_var, "avg frames", 1, 32)
        retries = read_int(self.sweep_retries_var, "retries", 0, 10)
        settings = argparse.Namespace(
            source=source, metric=self.sweep_metric_var.get(),
            scan=(scan_min, scan_max), steps=(coarse, fine),
            settle=settle, avg=avg, retries=retries)
        if source == "sim":
            settings.simfocus = read_int(self.sweep_simfocus_var, "sim focus")
            settings.simnoise = read_int(self.sweep_simnoise_var,
                                         "sim noise", 0, 100)
        return settings

    def _on_sweep_start(self) -> None:
        try:
            port, baud = self._connection_params()
            out_text = self.sweep_out_var.get().strip()
            if not out_text:
                raise ValueError("points CSV path is required")
            summary_text = (self.sweep_summary_path_var.get().strip()
                            or str(Path(out_text).with_suffix(".json")))
            settings = self._collect_sweep_settings()
        except ValueError as exc:
            self._report_error(str(exc))
            return

        out = Path(out_text)
        summary_path = Path(summary_text)
        self._clear_tree(self.sweep_tree)
        self.sweep_points = []
        self.sweep_start_info = {}
        self.sweep_result_var.set("Starting sweep...")
        self.sweep_chart.clear("Sweep running...")
        self.sweep_status_var.set("Starting...")
        self.sweep_plot_btn.state(["disabled"])
        self.last_sweep_out = None
        q = self.q

        def on_event(kind: str, payload) -> None:
            if kind == "start":
                q.put(("sweep_start", payload))
            elif kind == "point":
                q.put(("sweep_point", payload))
            elif kind == "line":
                q.put(("log", payload))

        def echo(line: str) -> None:
            q.put(("log", line))

        def on_command(command: str) -> None:
            q.put(("log", f"> {command}"))

        def worker() -> None:
            stop_event = self.stop_event
            link = self._open_link(port, baud)
            cancelled = False
            try:
                try:
                    result = cap.execute_sweep(
                        link, settings, COMMAND_TIMEOUT_S,
                        on_event=on_event, stop_event=stop_event,
                        echo=echo, on_command=on_command)
                except cap.SweepStopped as exc:
                    result = exc.result
                    cancelled = True
            finally:
                link.close()

            points = result["points"]
            start_info = result["start"]
            summary = result["summary"]
            saved = False
            if cancelled:
                if points:
                    cap.save_sweep_outputs(out, summary_path, start_info,
                                           points, {}, stopped=True)
                    saved = True
                    q.put(("log", f"wrote {len(points)} partial point(s) to {out}"))
                    q.put(("log", f"wrote partial summary to {summary_path}"))
                else:
                    q.put(("log", "sweep stopped before any point was measured"))
            else:
                cap.save_sweep_outputs(out, summary_path, start_info, points,
                                       summary)
                saved = True
                q.put(("log", f"wrote {len(points)} point(s) to {out}"))
                q.put(("log", f"wrote summary to {summary_path}"))
                q.put(("log", f"best pos={summary['best_position']} "
                              f"score={summary['best_score']:.3f} "
                              f"(coarse best {summary['coarse_best_position']}, "
                              f"{summary['elapsed_ms']} ms)"))
            q.put(("sweep_finished", {
                "cancelled": cancelled, "result": result, "out": str(out),
                "summary_path": str(summary_path), "saved": saved,
            }))

        if self._start_job("sweep", worker, stoppable=True):
            self.sweep_progress.start(12)

    def _on_sweep_stop(self) -> None:
        if self.job_kind == "sweep" and self.stop_event is not None:
            if not self.stop_event.is_set():
                self.stop_event.set()
                self.sweep_stop_btn.state(["disabled"])
                self._append_log("stop requested; sending 'af stop'...")
                self._set_status("Stopping sweep...", "busy")

    def _update_sweep_chart(self, points: list[dict], title: str,
                            peak: float | None = None) -> None:
        series = []
        styles = (
            ("coarse", "coarse", "#1f77b4", "o"),
            ("fine", "fine", "#e07b00", "s"),
        )
        for phase, label, color, marker in styles:
            subset = sorted((p for p in points if p["phase"] == phase),
                            key=lambda p: p["position"])
            if subset:
                series.append({
                    "label": label,
                    "positions": [p["position"] for p in subset],
                    "scores": [p["score"] for p in subset],
                    "color": color,
                    "marker": marker,
                })
        best_info = None
        if points:
            best = max(points, key=lambda p: p["score"])
            best_info = (float(best["position"]), float(best["score"]),
                         f"best ({best['position']})")
        self.sweep_chart.set_data(
            series, title=title, x_label="motor position", best=best_info,
            peak=peak,
            empty_text="Run a sweep to see the focus curve, or load an "
                       "existing CSV in the Plot tab.")

    def _handle_sweep_start(self, info: dict) -> None:
        self.sweep_start_info = info
        self._append_log(
            f"sweep {info['scan_min']}..{info['scan_max']} "
            f"coarse={info['coarse_step']} fine={info['fine_step']} "
            f"metric={info['metric']}")
        self.sweep_status_var.set(
            f"Running: {info['scan_min']}..{info['scan_max']} "
            f"coarse {info['coarse_step']} / fine {info['fine_step']} "
            f"({info['metric']})")

    def _handle_sweep_point(self, point: dict) -> None:
        self.sweep_points.append(point)
        self.sweep_tree.insert("", "end", values=(
            point["phase"], f"{point['index']}/{point['total']}",
            point["position"], f"{point['score']:.3f}"))
        self.sweep_tree.yview_moveto(1.0)
        self._update_sweep_chart(self.sweep_points, "Sweep running (live)")
        self.sweep_status_var.set(
            f"{point['phase']} {point['index']}/{point['total']} — "
            f"pos {point['position']}, score {point['score']:.3f}")

    def _handle_sweep_finished(self, payload: dict) -> None:
        self.sweep_progress.stop()
        result = payload["result"]
        points = list(result["points"])
        summary = result["summary"]
        out = payload["out"]
        self.sweep_points = points
        peak = plot.parabolic_peak(points)[0] if points else None
        if points:
            title = (f"Autofocus sweep (stopped): {Path(out).name}"
                     if payload["cancelled"]
                     else f"Autofocus sweep: {Path(out).name}")
            self._update_sweep_chart(points, title, peak=peak)
        else:
            self.sweep_chart.clear("Sweep produced no points")
        if payload["saved"]:
            self.last_sweep_out = out
            self.sweep_plot_btn.state(["!disabled"])

        if payload["cancelled"]:
            if points:
                text = (f"Stopped after {len(points)} point(s). "
                        f"Partial results saved to {out}")
                self.sweep_result_var.set(text)
                self.sweep_status_var.set(f"Stopped — {len(points)} point(s)")
                self._set_status("Sweep stopped; partial results saved.",
                                 "info")
            else:
                self.sweep_result_var.set(
                    "Sweep stopped before any point was measured.")
                self.sweep_status_var.set("Stopped")
                self._set_status("Sweep stopped.", "info")
            return

        if points:
            text = "\n".join([
                f"Best position {summary['best_position']} "
                f"(score {summary['best_score']:.3f})",
                f"Coarse best {summary['coarse_best_position']} "
                f"({summary['coarse_best_score']:.3f}); "
                f"{summary['coarse_points']} coarse + "
                f"{summary['fine_points']} fine points; "
                f"{summary['elapsed_ms']} ms",
                f"Saved {out} and {payload['summary_path']}",
            ])
            self.sweep_result_var.set(text)
            self.sweep_status_var.set(
                f"Done — best pos {summary['best_position']}, "
                f"score {summary['best_score']:.3f}")
            self._set_status(
                f"Sweep complete: best position {summary['best_position']} "
                f"(score {summary['best_score']:.3f})", "ok")
        else:
            self.sweep_result_var.set("Sweep finished with no points.")
            self._set_status("Sweep finished with no points", "error")

    def _on_sweep_plot(self) -> None:
        if self.last_sweep_out:
            self._load_plot_file(Path(self.last_sweep_out))
        else:
            self._report_error("run a sweep first")

    # -- Dump / Preview tab -------------------------------------------------

    def _build_dump_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.notebook.add(tab, text="Dump / Preview")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(2, weight=1)

        controls = ttk.Frame(tab)
        controls.grid(row=0, column=0, sticky="ew")
        controls.columnconfigure(1, weight=1)
        ttk.Label(controls, text="Output PGM:").grid(row=0, column=0,
                                                     sticky="w")
        self.dump_out_var = tk.StringVar(value="frame.pgm")
        ttk.Entry(controls, textvariable=self.dump_out_var).grid(
            row=0, column=1, sticky="ew", padx=(4, 4))
        ttk.Button(controls, text="Browse...", width=9,
                   command=self._browse_dump_out).grid(
            row=0, column=2, padx=(0, 8))
        self.dump_start_btn = ttk.Button(controls, text="Dump Frame",
                                         command=self._on_dump)
        self.dump_start_btn.grid(row=0, column=3)
        self._register_busy_buttons(self.dump_start_btn)

        info_row = ttk.Frame(tab)
        info_row.grid(row=1, column=0, sticky="ew", pady=(6, 4))
        info_row.columnconfigure(3, weight=1)
        self.dump_progress = ttk.Progressbar(info_row, mode="determinate",
                                             maximum=1, value=0, length=180)
        self.dump_progress.grid(row=0, column=0, padx=(0, 8))
        ttk.Button(info_row, text="Load PGM...", width=11,
                   command=self._on_load_pgm).grid(row=0, column=1,
                                                   padx=(0, 4))
        ttk.Button(info_row, text="Save PNG...", width=11,
                   command=self._on_save_preview_png).grid(row=0, column=2,
                                                           padx=(0, 10))
        self.dump_info_var = tk.StringVar(
            value="No image loaded. 'Dump Frame' sends 'stream off' and "
                  "'source camera', then downloads the luma PGM.")
        ttk.Label(info_row, textvariable=self.dump_info_var,
                  foreground="#333333", justify="left", wraplength=520).grid(
            row=0, column=3, sticky="w")

        self.dump_canvas = tk.Canvas(tab, background="#1e1e1e",
                                     highlightthickness=1,
                                     highlightbackground="#c8c8c8",
                                     height=340)
        self.dump_canvas.grid(row=2, column=0, sticky="nsew")
        self.dump_canvas.bind("<Configure>",
                              lambda _e: self._schedule_preview())

    def _browse_dump_out(self) -> None:
        self._ask_save_path(self.dump_out_var, "Luma PGM output", ".pgm",
                            [("PGM images", "*.pgm"), ("All files", "*.*")])

    def _on_dump(self) -> None:
        try:
            port, baud = self._connection_params()
            out_text = self.dump_out_var.get().strip()
            if not out_text:
                raise ValueError("output PGM path is required")
        except ValueError as exc:
            self._report_error(str(exc))
            return
        out = Path(out_text)
        self.dump_progress.configure(maximum=1, value=0)
        self.dump_info_var.set(
            "Requesting dump (stream off, source camera)...")
        q = self.q

        def worker() -> None:
            link = self._open_link(port, baud)
            try:
                info = cap.dump_frame(
                    link, COMMAND_TIMEOUT_S,
                    on_line=lambda line: q.put(("log", line)),
                    on_progress=lambda got, total: q.put(
                        ("dump_progress", (got, total))),
                    on_command=lambda command: q.put(
                        ("log", f"> {command}")),
                )
            finally:
                link.close()
            cap.write_pgm(out, info["width"], info["height"], info["pixels"])
            q.put(("log", f"wrote {info['width']}x{info['height']} luma "
                          f"image to {out}"))
            trailer = info["trailer"]
            if trailer is None or not trailer.startswith("DUMP,DONE"):
                q.put(("log", f"warning: unexpected dump trailer "
                              f"{trailer!r}"))
            q.put(("dump_finished", {
                "width": info["width"], "height": info["height"],
                "pixels": info["pixels"], "out": str(out),
            }))

        self._start_job("dump", worker)

    def _handle_dump_progress(self, payload: tuple[int, int]) -> None:
        got, total = payload
        self.dump_progress.configure(maximum=max(1, total), value=got)
        self.dump_info_var.set(
            f"Receiving luma bytes: {got} / {total} ({100.0 * got / max(1, total):.0f}%)")

    def _handle_dump_finished(self, payload: dict) -> None:
        width = payload["width"]
        height = payload["height"]
        pixels = payload["pixels"]
        out = payload["out"]
        self.dump_progress.configure(maximum=max(1, width * height),
                                     value=width * height)
        self._set_preview(width, height, pixels)
        self.dump_info_var.set(self._format_preview_info(
            width, height, pixels, out))
        self._set_status(f"Dumped {width}x{height} luma to {out}", "ok")

    @staticmethod
    def _format_preview_info(width: int, height: int, pixels: bytes,
                             source: str) -> str:
        lo = min(pixels)
        hi = max(pixels)
        mean = sum(pixels) / max(1, len(pixels))
        return (f"{width}x{height} luma — min {lo}, mean {mean:.1f}, "
                f"max {hi}; {source}")

    def _set_preview(self, width: int, height: int, pixels: bytes) -> None:
        self._preview_raw = (width, height, bytes(pixels))
        self._render_preview()

    def _schedule_preview(self) -> None:
        if self._preview_after is not None:
            try:
                self.root.after_cancel(self._preview_after)
            except tk.TclError:
                pass
        self._preview_after = self.root.after(120, self._render_preview_now)

    def _render_preview_now(self) -> None:
        self._preview_after = None
        self._render_preview()

    def _render_preview(self) -> None:
        canvas = self.dump_canvas
        canvas.delete("all")
        cw = canvas.winfo_width()
        ch = canvas.winfo_height()
        if cw <= 2 or ch <= 2:
            return
        if self._preview_raw is None:
            canvas.create_text(cw / 2, ch / 2,
                               text="No image yet\nUse 'Dump Frame' or "
                                    "'Load PGM...'",
                               fill="#aaaaaa", justify="center")
            return
        width, height, pixels = self._preview_raw
        new_w, new_h = fit_size(width, height, cw - 8, ch - 8)
        scaled = resize_gray(width, height, pixels, new_w, new_h)
        png = encode_gray_png(new_w, new_h, scaled)
        try:
            photo = tk.PhotoImage(
                master=self.root,
                data=base64.b64encode(png).decode("ascii"))
        except tk.TclError as exc:
            self.dump_info_var.set(f"Cannot render preview: {exc}")
            return
        self._preview_photo = photo
        canvas.create_image(cw // 2, ch // 2, image=photo, anchor="center")

    def _on_load_pgm(self) -> None:
        path = filedialog.askopenfilename(
            parent=self.root, title="Open PGM image",
            filetypes=[("PGM images", "*.pgm"), ("All files", "*.*")])
        if not path:
            return
        self._load_pgm_file(Path(path))

    def _load_pgm_file(self, path: Path) -> None:
        try:
            width, height, pixels = cap.parse_pgm(path.read_bytes())
        except (OSError, ValueError) as exc:
            self._report_error(f"cannot load {path}: {exc}")
            return
        self.dump_out_var.set(str(path))
        self._set_preview(width, height, pixels)
        self.dump_progress.configure(maximum=max(1, width * height),
                                     value=width * height)
        self.dump_info_var.set(self._format_preview_info(
            width, height, pixels, str(path)))
        self._append_log(f"loaded {width}x{height} PGM from {path}")
        self._set_status(f"Loaded {width}x{height} PGM from {path}", "ok")

    def _on_save_preview_png(self) -> None:
        if self._preview_raw is None:
            self._report_error("no image loaded to save")
            return
        path = filedialog.asksaveasfilename(
            parent=self.root, title="Save preview PNG",
            initialfile="frame.png", defaultextension=".png",
            filetypes=[("PNG images", "*.png"), ("All files", "*.*")])
        if not path:
            return
        width, height, pixels = self._preview_raw
        try:
            Path(path).write_bytes(encode_gray_png(width, height, pixels))
        except (OSError, ValueError) as exc:
            self._report_error(f"cannot save PNG: {exc}")
            return
        self._append_log(f"wrote {width}x{height} PNG to {path}")
        self._set_status(f"Saved PNG preview to {path}", "ok")

    # -- Monitor tab --------------------------------------------------------

    def _build_monitor_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.notebook.add(tab, text="Monitor")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(2, weight=1)

        controls = ttk.Frame(tab)
        controls.grid(row=0, column=0, sticky="ew")
        controls.columnconfigure(4, weight=1)
        ttk.Label(controls, text="Duration (s):").grid(row=0, column=0,
                                                       sticky="w")
        self.mon_duration_var = tk.StringVar(value="10")
        ttk.Entry(controls, textvariable=self.mon_duration_var, width=6).grid(
            row=0, column=1, padx=(4, 2), sticky="w")
        ttk.Label(controls, text="0 = until Stop", foreground="#666666").grid(
            row=0, column=2, padx=(0, 12), sticky="w")
        ttk.Label(controls, text="Output CSV:").grid(row=0, column=3,
                                                     sticky="w")
        self.mon_out_var = tk.StringVar(value="frames.csv")
        ttk.Entry(controls, textvariable=self.mon_out_var).grid(
            row=0, column=4, sticky="ew", padx=(4, 4))
        ttk.Button(controls, text="Browse...", width=9,
                   command=self._browse_mon_out).grid(
            row=0, column=5, padx=(0, 8))
        self.mon_start_btn = ttk.Button(controls, text="Start",
                                        command=self._on_monitor_start)
        self.mon_start_btn.grid(row=0, column=6, padx=(0, 4))
        self.mon_stop_btn = ttk.Button(controls, text="Stop",
                                       command=self._on_monitor_stop,
                                       state="disabled")
        self.mon_stop_btn.grid(row=0, column=7)
        self._register_busy_buttons(self.mon_start_btn)

        info_row = ttk.Frame(tab)
        info_row.grid(row=1, column=0, sticky="ew", pady=(8, 6))
        self.mon_progress = ttk.Progressbar(info_row, mode="indeterminate",
                                            length=130)
        self.mon_progress.grid(row=0, column=0, padx=(0, 8), sticky="w")
        self.mon_status_var = tk.StringVar(value="Idle")
        ttk.Label(info_row, textvariable=self.mon_status_var).grid(
            row=0, column=1, sticky="w")

        results = ttk.Frame(tab)
        results.grid(row=2, column=0, sticky="nsew")
        results.columnconfigure(1, weight=1)
        results.rowconfigure(0, weight=1)
        left = ttk.Frame(results)
        left.grid(row=0, column=0, sticky="nsew", padx=(0, 8))
        left.columnconfigure(0, weight=1)
        left.rowconfigure(0, weight=1)
        tree_frame, self.mon_tree = self._make_tree(
            left, ("seq", "time", "position", "score"),
            {"seq": "Seq", "time": "Time (ms)", "position": "Motor pos",
             "score": "Score"},
            widths={"seq": 50, "time": 74, "position": 70, "score": 90},
            height=9)
        tree_frame.grid(row=0, column=0, sticky="nsew")
        self.mon_plot_btn = ttk.Button(left, text="View CSV in Plot tab",
                                       command=self._on_monitor_plot,
                                       state="disabled")
        self.mon_plot_btn.grid(row=1, column=0, sticky="w", pady=(6, 0))
        self.mon_chart = ScoreChart(
            results, height=300,
            empty_text="Start monitoring to see live frame scores.")
        self.mon_chart.grid(row=0, column=1, sticky="nsew")
        self.monitor_frames: list[dict] = []

    def _browse_mon_out(self) -> None:
        self._ask_save_path(self.mon_out_var, "Monitored frames CSV", ".csv",
                            [("CSV files", "*.csv"), ("All files", "*.*")])

    def _on_monitor_start(self) -> None:
        try:
            port, baud = self._connection_params()
            duration = float(self.mon_duration_var.get().strip() or "0")
            if duration < 0:
                raise ValueError("duration must be >= 0 seconds")
            out_text = self.mon_out_var.get().strip()
            if not out_text:
                raise ValueError("output CSV path is required")
        except ValueError as exc:
            self._report_error(str(exc))
            return
        out = Path(out_text)
        self._clear_tree(self.mon_tree)
        self.monitor_frames = []
        self.mon_status_var.set("Starting stream...")
        self.mon_chart.clear("Waiting for FRAME telemetry...")
        self.mon_plot_btn.state(["disabled"])
        self.last_monitor_out = None
        q = self.q

        def worker() -> None:
            stop_event = self.stop_event
            link = self._open_link(port, baud)
            try:
                q.put(("log", "> stream on"))
                frames = cap.stream_frames(
                    link, duration if duration > 0 else None,
                    on_frame=lambda row: q.put(("mon_frame", row)),
                    on_line=lambda line: q.put(("log", line)),
                    stop_event=stop_event,
                    on_start=lambda: q.put(("log", "streaming...")),
                )
            finally:
                link.close()
            saved = False
            if frames:
                cap.save_frames_csv(out, frames)
                saved = True
                q.put(("log", f"wrote {len(frames)} frame(s) to {out}"))
            else:
                q.put(("log", "no frames received"))
            q.put(("mon_finished", {"frames": frames, "out": str(out),
                                    "saved": saved}))

        if self._start_job("monitor", worker, stoppable=True):
            self.mon_progress.start(12)

    def _on_monitor_stop(self) -> None:
        if self.job_kind == "monitor" and self.stop_event is not None:
            if not self.stop_event.is_set():
                self.stop_event.set()
                self.mon_stop_btn.state(["disabled"])
                self._append_log("stop requested; turning streaming off...")
                self._set_status("Stopping monitor...", "busy")

    def _update_mon_chart(self) -> None:
        points = self.monitor_frames
        best_info = None
        if points:
            best = max(points, key=lambda row: row["score"])
            best_info = (float(best["seq"]), float(best["score"]),
                         f"best seq ({best['seq']})")
        series = []
        if points:
            series.append({
                "label": "score",
                "positions": [row["seq"] for row in points],
                "scores": [row["score"] for row in points],
                "color": "#1f77b4",
                "marker": "o",
            })
        self.mon_chart.set_data(
            series, title="Streaming frame scores", x_label="frame sequence",
            best=best_info, peak=None,
            empty_text="Waiting for FRAME telemetry...")

    def _handle_mon_frame(self, row: dict) -> None:
        self.monitor_frames.append(row)
        self.mon_tree.insert("", "end", values=(
            row["seq"], row["time_ms"], row["motor_pos"],
            f"{row['score']:.3f}"))
        self.mon_tree.yview_moveto(1.0)
        self._update_mon_chart()
        self.mon_status_var.set(
            f"{len(self.monitor_frames)} frame(s) — seq {row['seq']}, "
            f"pos {row['motor_pos']}, score {row['score']:.3f}")

    def _handle_mon_finished(self, payload: dict) -> None:
        self.mon_progress.stop()
        frames = payload["frames"]
        out = payload["out"]
        if payload["saved"]:
            self.last_monitor_out = out
            self.mon_plot_btn.state(["!disabled"])
            self.mon_status_var.set(f"Received {len(frames)} frame(s) -> {out}")
            self._set_status(
                f"Monitor finished: {len(frames)} frame(s) saved to {out}",
                "ok")
        else:
            self.mon_status_var.set("No frames received")
            self._set_status("Monitor finished with no frames", "info")

    def _on_monitor_plot(self) -> None:
        if self.last_monitor_out:
            self._load_plot_file(Path(self.last_monitor_out))
        else:
            self._report_error("run the monitor first")

    # -- Plot tab -----------------------------------------------------------

    def _build_plot_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.plot_tab = tab
        self.notebook.add(tab, text="Plot")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(2, weight=1)

        controls = ttk.Frame(tab)
        controls.grid(row=0, column=0, sticky="ew")
        controls.columnconfigure(1, weight=1)
        ttk.Label(controls, text="Input CSV:").grid(row=0, column=0, sticky="w")
        self.plot_input_var = tk.StringVar()
        ttk.Entry(controls, textvariable=self.plot_input_var).grid(
            row=0, column=1, sticky="ew", padx=(4, 4))
        ttk.Button(controls, text="Browse...", width=9,
                   command=self._browse_plot_input).grid(
            row=0, column=2, padx=(0, 8))
        ttk.Label(controls, text="Mode:").grid(row=0, column=3, sticky="w")
        self.plot_mode_var = tk.StringVar(value="auto")
        ttk.Combobox(controls, textvariable=self.plot_mode_var, width=7,
                     values=("auto", "sweep", "frames"),
                     state="readonly").grid(row=0, column=4, padx=(4, 8),
                                            sticky="w")
        ttk.Label(controls, text="Title:").grid(row=0, column=5, sticky="w")
        self.plot_title_var = tk.StringVar()
        ttk.Entry(controls, textvariable=self.plot_title_var, width=20).grid(
            row=0, column=6, padx=(4, 8), sticky="w")
        ttk.Button(controls, text="Plot", command=self._on_plot).grid(
            row=0, column=7)

        header = ttk.Frame(tab)
        header.grid(row=1, column=0, sticky="ew", pady=(6, 4))
        header.columnconfigure(0, weight=1)
        self.plot_status_var = tk.StringVar(
            value="Load an af_points.csv or frames.csv file, or use the "
                  "'View CSV in Plot tab' buttons.")
        ttk.Label(header, textvariable=self.plot_status_var,
                  foreground="#333333").grid(row=0, column=0, sticky="w")
        self.plot_png_btn = ttk.Button(header, text="Export PNG...",
                                       command=self._on_export_png,
                                       state="disabled")
        self.plot_png_btn.grid(row=0, column=1, sticky="e")

        self.plot_chart = ScoreChart(
            tab, height=320,
            empty_text="Load a sweep CSV or a frames CSV to plot the focus "
                       "score.")
        self.plot_chart.grid(row=2, column=0, sticky="nsew")

        summary_frame = ttk.Frame(tab)
        summary_frame.grid(row=3, column=0, sticky="ew", pady=(6, 0))
        summary_frame.columnconfigure(0, weight=1)
        self.plot_summary = tk.Text(summary_frame, height=7, wrap="none",
                                    font="TkFixedFont", state="disabled")
        self.plot_summary.grid(row=0, column=0, sticky="ew")
        summary_scroll = ttk.Scrollbar(summary_frame, orient="vertical",
                                       command=self.plot_summary.yview)
        self.plot_summary.configure(yscrollcommand=summary_scroll.set)
        summary_scroll.grid(row=0, column=1, sticky="ns")

    def _browse_plot_input(self) -> None:
        path = filedialog.askopenfilename(
            parent=self.root, title="Open CSV for plotting",
            filetypes=[("CSV files", "*.csv"), ("All files", "*.*")])
        if path:
            self.plot_input_var.set(path)

    def _load_plot_file(self, path: Path, mode: str = "auto") -> None:
        self.plot_input_var.set(str(path))
        self.plot_mode_var.set(mode)
        self.notebook.select(self.plot_tab)
        self._on_plot()

    def _set_plot_summary(self, text: str) -> None:
        self.plot_summary.configure(state="normal")
        self.plot_summary.delete("1.0", "end")
        self.plot_summary.insert("1.0", text + "\n")
        self.plot_summary.configure(state="disabled")

    def _on_plot(self) -> None:
        text = self.plot_input_var.get().strip()
        if not text:
            self._report_error("choose a CSV file to plot")
            return
        path = Path(text)
        if not path.is_file():
            self._report_error(f"file not found: {path}")
            return
        mode = self.plot_mode_var.get()
        title = self.plot_title_var.get().strip()
        try:
            if mode == "auto":
                _, fields = plot.read_rows(path)
                mode = ("frames" if "motor_pos" in fields and "phase" not in fields
                        else "sweep")
            if mode == "sweep":
                points, _ = plot.load_points(path)
                best = max(points, key=lambda p: p["score"])
                peak, _ = plot.parabolic_peak(points)
                series = []
                styles = (
                    ("coarse", "coarse", "#1f77b4", "o"),
                    ("fine", "fine", "#e07b00", "s"),
                )
                for phase, label, color, marker in styles:
                    subset = sorted((p for p in points if p["phase"] == phase),
                                    key=lambda p: p["position"])
                    if subset:
                        series.append({
                            "label": label,
                            "positions": [p["position"] for p in subset],
                            "scores": [p["score"] for p in subset],
                            "color": color,
                            "marker": marker,
                        })
                shown_title = title or f"Autofocus sweep: {path.name}"
                self.plot_chart.set_data(
                    series, title=shown_title, x_label="motor position",
                    best=(float(best["position"]), float(best["score"]),
                          f"best ({best['position']})"),
                    peak=peak)
                self._set_plot_summary(plot.format_table(points))
                self._plot_state = {
                    "mode": "sweep", "points": points,
                    "title": shown_title, "filename": path.name,
                }
                self.plot_status_var.set(
                    f"Sweep: {len(points)} point(s), measured peak "
                    f"{best['position']} ({best['score']:.3f})")
                self._set_status(
                    f"Plotted {len(points)} sweep point(s) from {path}", "ok")
            else:
                frames, _ = plot.load_frames(path)
                best = max(frames, key=lambda f: f["score"])
                series = [{
                    "label": "score",
                    "positions": [f["seq"] for f in frames],
                    "scores": [f["score"] for f in frames],
                    "color": "#1f77b4",
                    "marker": "o",
                }]
                shown_title = title or f"Frame scores: {path.name}"
                self.plot_chart.set_data(
                    series, title=shown_title, x_label="frame sequence",
                    best=(float(best["seq"]), float(best["score"]),
                          f"best seq ({best['seq']})"),
                    peak=None)
                self._set_plot_summary(plot.format_frames_summary(frames))
                self._plot_state = {
                    "mode": "frames", "frames": frames,
                    "title": shown_title, "filename": path.name,
                }
                self.plot_status_var.set(
                    f"Frames: {len(frames)} frame(s), best seq "
                    f"{best['seq']} ({best['score']:.3f})")
                self._set_status(
                    f"Plotted {len(frames)} frame(s) from {path}", "ok")
            self.plot_png_btn.state(["!disabled"])
        except (SystemExit, Exception) as exc:  # noqa: BLE001
            message = str(exc) or exc.__class__.__name__
            self.plot_png_btn.state(["disabled"])
            self._plot_state = None
            self._report_error(message)

    def _on_export_png(self) -> None:
        if not self._plot_state:
            self._report_error("plot a CSV first")
            return
        frames_mode = self._plot_state["mode"] == "frames"
        default = "frames_plot.png" if frames_mode else "af_curve.png"
        path = filedialog.asksaveasfilename(
            parent=self.root, title="Export PNG chart", initialfile=default,
            defaultextension=".png",
            filetypes=[("PNG images", "*.png"), ("All files", "*.*")])
        if not path:
            return
        errors: list[str] = []
        if frames_mode:
            ok = plot.plot_frames_png(self._plot_state["frames"], Path(path),
                                      self._plot_state["title"],
                                      on_error=errors.append)
        else:
            ok = plot.plot_png(self._plot_state["points"], Path(path),
                               self._plot_state["title"],
                               on_error=errors.append)
        if not ok:
            message = errors[0] if errors else "PNG export failed"
            self._append_log(message)
            self._report_error(message)
            return
        self._append_log(f"wrote PNG chart to {path}")
        self._set_status(f"Saved PNG chart to {path}", "ok")

    # -- Console tab --------------------------------------------------------

    def _build_console_tab(self) -> None:
        tab = ttk.Frame(self.notebook, padding=10)
        self.notebook.add(tab, text="Console")
        tab.columnconfigure(0, weight=1)
        tab.rowconfigure(1, weight=1)

        header = ttk.Frame(tab)
        header.grid(row=0, column=0, sticky="ew", pady=(0, 4))
        header.columnconfigure(0, weight=1)
        ttk.Label(header, text="Activity log and raw console (diagnostics: "
                               "version, status, help, source, period, "
                               "simfocus ...)", foreground="#555555").grid(
            row=0, column=0, sticky="w")
        ttk.Button(header, text="Save Log...", width=11,
                   command=self._on_save_log).grid(row=0, column=1,
                                                   padx=(8, 4))
        ttk.Button(header, text="Clear", width=7,
                   command=self._on_clear_log).grid(row=0, column=2)

        log_frame = ttk.Frame(tab)
        log_frame.grid(row=1, column=0, sticky="nsew")
        log_frame.columnconfigure(0, weight=1)
        log_frame.rowconfigure(0, weight=1)
        self.log_text = tk.Text(log_frame, wrap="word", height=18,
                                state="disabled", font="TkFixedFont")
        self.log_text.grid(row=0, column=0, sticky="nsew")
        scroll = ttk.Scrollbar(log_frame, orient="vertical",
                               command=self.log_text.yview)
        self.log_text.configure(yscrollcommand=scroll.set)
        scroll.grid(row=0, column=1, sticky="ns")

        send_row = ttk.Frame(tab)
        send_row.grid(row=2, column=0, sticky="ew", pady=(8, 0))
        send_row.columnconfigure(1, weight=1)
        ttk.Label(send_row, text="Command:").grid(row=0, column=0, sticky="w")
        self.console_cmd_var = tk.StringVar()
        self.console_entry = ttk.Entry(send_row,
                                       textvariable=self.console_cmd_var)
        self.console_entry.grid(row=0, column=1, sticky="ew", padx=(4, 4))
        self.console_entry.bind("<Return>",
                                lambda _e: self._on_console_send())
        self.console_send_btn = ttk.Button(send_row, text="Send", width=8,
                                           command=self._on_console_send)
        self.console_send_btn.grid(row=0, column=2)
        self._register_busy_buttons(self.console_send_btn)
        ttk.Label(tab, text="Raw 'dump' is blocked here because the PGM "
                            "payload is binary; use the Dump / Preview tab.",
                  foreground="#666666").grid(row=3, column=0, sticky="w",
                                             pady=(4, 0))

    def _on_clear_log(self) -> None:
        self.log_text.configure(state="normal")
        self.log_text.delete("1.0", "end")
        self.log_text.configure(state="disabled")

    def _on_save_log(self) -> None:
        path = filedialog.asksaveasfilename(
            parent=self.root, title="Save activity log",
            initialfile="af_gui_log.txt", defaultextension=".txt",
            filetypes=[("Text files", "*.txt"), ("All files", "*.*")])
        if not path:
            return
        text = self.log_text.get("1.0", "end-1c")
        try:
            Path(path).write_text(text + "\n", encoding="utf-8")
        except OSError as exc:
            self._report_error(f"cannot save log: {exc}")
            return
        self._set_status(f"Saved log to {path}", "ok")

    def _on_console_send(self) -> None:
        command = self.console_cmd_var.get().strip()
        if not command:
            return
        if any(ch in command for ch in "\r\n"):
            self._report_error("command must be a single line")
            return
        if command == "dump" or command.startswith("dump "):
            self._report_error("use the Dump / Preview tab for binary PGM dumps")
            return
        try:
            port, baud = self._connection_params()
        except ValueError as exc:
            self._report_error(str(exc))
            return
        q = self.q

        def worker() -> None:
            link = self._open_link(port, baud)
            try:
                q.put(("log", f"> {command}"))
                lines = link.collect(command, idle_s=0.35, total_s=10.0)
                for line in lines:
                    q.put(("log", line))
                if not lines:
                    q.put(("log", "no reply"))
                elif any(line.startswith("ERR") for line in lines):
                    q.put(("status", (f"Firmware rejected '{command}'",
                                      "error")))
                else:
                    q.put(("status", (f"Sent '{command}' "
                                      f"({len(lines)} reply line(s))", "ok")))
            finally:
                link.close()

        if self._start_job("console", worker):
            self.console_cmd_var.set("")

    # -- connection-bar actions --------------------------------------------

    def _on_status(self) -> None:
        try:
            port, baud = self._connection_params()
        except ValueError as exc:
            self._report_error(str(exc))
            return
        q = self.q

        def worker() -> None:
            link = self._open_link(port, baud)
            try:
                q.put(("log", "> status"))
                lines = link.collect("status", idle_s=0.3)
                for line in lines:
                    q.put(("log", line))
                if not lines:
                    raise RuntimeError("no response to 'status'")
            finally:
                link.close()
            q.put(("status", (f"Status received ({len(lines)} line(s))", "ok")))

        self._start_job("status", worker)

    def _on_selftest(self) -> None:
        try:
            port, baud = self._connection_params()
        except ValueError as exc:
            self._report_error(str(exc))
            return
        q = self.q

        def worker() -> None:
            link = self._open_link(port, baud)
            try:
                q.put(("log", "> test"))
                lines = link.collect("test", idle_s=0.3, total_s=10.0)
                for line in lines:
                    q.put(("log", line))
            finally:
                link.close()
            result = next((line for line in lines
                           if line.startswith("TEST ")), None)
            if result is None:
                raise RuntimeError("no TEST reply received")
            if "FAIL" in result:
                q.put(("status", (f"Self-test FAILED: {result}", "error")))
            else:
                q.put(("status", (f"Self-test passed: {result}", "ok")))

        self._start_job("selftest", worker)

    # -- queue event dispatch ----------------------------------------------

    def _handle_job_error(self, message: str) -> None:
        self._report_error(message)
        if self.job_kind == "capture":
            self.cap_status_var.set("Error — see Console log")
        elif self.job_kind == "sweep":
            self.sweep_status_var.set("Error — see Console log")
            if not self.sweep_result_var.get().startswith("Best"):
                self.sweep_result_var.set("Sweep failed: " + message)
        elif self.job_kind == "dump":
            self.dump_info_var.set("Dump failed: " + message)
        elif self.job_kind == "monitor":
            self.mon_status_var.set("Error — see Console log")

    def _handle_job_end(self, kind: str) -> None:
        if kind == "sweep":
            self.sweep_progress.stop()
        elif kind == "monitor":
            self.mon_progress.stop()
        self.busy = False
        self.job_kind = None
        self.stop_event = None
        for button in self.busy_buttons:
            button.state(["!disabled"])
        self.sweep_stop_btn.state(["disabled"])
        self.mon_stop_btn.state(["disabled"])
        if self.status_var.get().startswith("Busy:"):
            self._set_status("Ready", "info")

    def _handle_event(self, kind: str, payload) -> None:
        if kind == "log":
            self._append_log(payload)
        elif kind == "status":
            text, level = payload
            self._set_status(text, level)
        elif kind == "error":
            self._handle_job_error(payload)
        elif kind == "job_end":
            self._handle_job_end(payload)
        elif kind == "cap_frame":
            self._handle_cap_frame(payload)
        elif kind == "cap_finished":
            self._handle_cap_finished(payload)
        elif kind == "sweep_start":
            self._handle_sweep_start(payload)
        elif kind == "sweep_point":
            self._handle_sweep_point(payload)
        elif kind == "sweep_finished":
            self._handle_sweep_finished(payload)
        elif kind == "dump_progress":
            self._handle_dump_progress(payload)
        elif kind == "dump_finished":
            self._handle_dump_finished(payload)
        elif kind == "mon_frame":
            self._handle_mon_frame(payload)
        elif kind == "mon_finished":
            self._handle_mon_finished(payload)
        else:
            self._append_log(f"{kind}: {payload}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Desktop GUI for the NUCLEO-H753ZI BT.656 autofocus "
                    "firmware and host tools.")
    parser.add_argument(
        "--version", action="version",
        version=f"%(prog)s {APP_VERSION}")
    parser.add_argument(
        "--port", help="serial port, e.g. COM5 (default: auto-detect ST-LINK)")
    parser.add_argument("--baud", type=int, default=cap.BAUD_DEFAULT,
                        help=f"baud rate (default: {cap.BAUD_DEFAULT})")
    parser.add_argument(
        "--smoke-test", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    try:
        root = tk.Tk()
    except tk.TclError as exc:
        _print_stderr(f"cannot start tkinter GUI: {exc}")
        return 1
    try:
        app = AfGui(root, port=args.port, baud=args.baud)
        if args.smoke_test:
            errors: list[str] = []
            smoke_png = (Path(tempfile.gettempdir())
                         / f"af_gui_smoke_{time.time_ns()}.png")
            smoke_points = [
                {"phase": "coarse", "position": 0, "score": 10.0},
                {"phase": "fine", "position": 100, "score": 25.0},
            ]
            ok = plot.plot_png(smoke_points, smoke_png, "GUI smoke test",
                               on_error=errors.append)
            try:
                png_ok = (ok and smoke_png.exists()
                          and smoke_png.read_bytes().startswith(b"\x89PNG"))
            except OSError:
                png_ok = False
            finally:
                try:
                    smoke_png.unlink()
                except OSError:
                    pass
            if not png_ok:
                _print_stderr("smoke test failed: "
                              + (errors[0] if errors else "PNG export failed"))
                app._on_close()
                return 1
            root.after(600, app._on_close)
        root.mainloop()
    except Exception as exc:  # noqa: BLE001
        _print_stderr(f"GUI error: {exc}")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
