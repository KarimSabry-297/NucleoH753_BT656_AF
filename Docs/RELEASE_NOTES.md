# Release Notes — NUCLEO-H753ZI BT.656 Autofocus Console v1.0.0

Released: 2026-12-17

## Highlights

- Standalone Windows x64 desktop GUI (`NucleoH753_AF_GUI.exe`) for the
  NUCLEO-H753ZI BT.656 autofocus firmware and host-tool protocol.
- No Python installation is required on the target PC. Python 3.15, Tk 9.0,
  `pyserial` 3.5 and `matplotlib` 3.11 are bundled in the executable.
- Six workflow tabs:
  - **Capture** — capture 1–20 fields, live FRAME table, CSV output, chart.
  - **Autofocus Sweep** — coarse/fine sweep settings, retries and averaging,
    live score chart and point table, Stop support, CSV + JSON summary.
    Works with `source sim` without a camera or motor.
  - **Dump / Preview** — PGM luma dump with byte progress, preview canvas
    (resizable, no Pillow dependency), load existing PGM, export PNG preview.
  - **Monitor** — periodic FRAME telemetry, live chart, CSV recording, Stop.
  - **Plot** — open sweep or frame CSVs, tkinter chart, table/summary,
    parabolic peak estimate, and PNG chart export.
  - **Console** — full activity log, raw firmware command entry, log save.
- Connection bar with ST-LINK VCP auto-detection, port refresh, configurable
  baud rate (default 921600), firmware `status` and on-target self-test.
- Desktop integration: custom multi-resolution icon (16–256 px) and Windows
  version metadata (`FileVersion` / `ProductVersion` 1.0.0).

## Firmware compatibility

The GUI drives the protocol implemented by the NUCLEO-H753ZI BT.656 autofocus
firmware in this repository, including simulated capture source, autofocus
sweep, PGM dump and streaming telemetry. The firmware release image is not part
of this GUI-only package; build/flash it from the repository root.

## Packaging

- Built with PyInstaller 6.22.3 (`--onefile --windowed`) on Python 3.15.3.
- Bundled runtime dependencies: `pyserial` 3.5, `matplotlib` 3.11.2 (with
  NumPy, Pillow, fontTools and Agg backend), Tcl/Tk 9.0.
- The single executable supports `--port COMx` and `--baud N` launch options.

## Verification performed

- Host-tool suite (`Tests/tools/test_host_tools.py`): **15 tests passed** in
  the release build environment, covering CLI helpers and real-Tk GUI
  workflows (capture, sweep, stop, dump/preview, monitor, plotting, console)
  against an in-memory fake firmware.
- Frozen executable smoke test: GUI window creation, serial port enumeration,
  bundled matplotlib Agg PNG chart export, and clean shutdown all passed.
- The smoke test uses a temporary PNG that is deleted automatically.

## Known limitations

- The executable is not code-signed, so Windows SmartScreen may show an
  "Unknown publisher" warning on first launch.
- Real board/camera/motor operation could not be verified in the build
  environment (no ST-LINK, camera or motor attached). Firmware camera/decoder
  configuration (SCCB/I2C) remains out of scope, and the firmware motor backend
  is simulated.
- The standalone package contains the GUI application only. The CLI tools
  (`Tools/af_capture.py`, `Tools/af_plot.py`) and their source remain in the
  repository; the GUI shares their protocol, parsing and file-format code.
- Streaming telemetry is intended for diagnostics; stop monitoring before
  invoking a blocking PGM dump.
