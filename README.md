# NUCLEO-H753ZI BT.656 Focus / Autofocus Firmware

Firmware for the **STM32H753ZI NUCLEO-144** board that captures an 8-bit
embedded-sync **BT.656** video field with the internal DCMI + DMA, extracts the
luma plane, computes a focus score, and finds the best focus position with a
coarse-to-fine motor sweep.

The video path, metrics, sweep state machine, and host tools (CLI and tkinter
GUI) are complete and build cleanly. The motor is behind a small ECUAL
abstraction with a simulated backend; a real stepper/servo backend can be added
without touching the autofocus logic. Camera/decoder configuration (SCCB/I2C)
is intentionally out of scope: the firmware expects an already-configured PAL
source.

```
BT.656 source ──8-bit──> DCMI ──DMA──> AXI SRAM raw field
                                          │
                                          ▼
                                   luma extraction (720×288)
                                          │
                                          ▼
                        Tenengrad/Sobel + optional Laplacian
                                          │
                                          ▼
                     coarse sweep → fine sweep → best position
                                          │
                                          ▼
                                   motor abstraction
```

## Features

- One-shot snapshot capture of a **PAL 625/50 field** (720×288 luma) using
  DCMI embedded sync and DMA2 Stream 3, with a 414,720-byte raw buffer.
- **Tenengrad/Sobel** focus score (default) and optional **Laplacian
  variance**, both computed on a configurable region of interest (central 50 %
  by default).
- Non-blocking **coarse + fine autofocus sweep** (default: 0…1000 in steps of
  100, then ±100 in steps of 20), frame averaging, per-point retries, and a
  final move to the best position.
- Clear layering: **MCAL → ECUAL → Services → APP**, with no HAL dependency in
  the metric and sweep code (both are tested on the host).
- Line-oriented UART console at **921600 baud** with human-readable status,
  CSV-friendly `FRAME` / `AF` telemetry, and binary **PGM** frame dumps.
- **Synthetic source** (`source sim`) that produces a Lorentzian score peak, so
  the whole autofocus path can be exercised without a camera or motor.
- Host tools for capture, sweeps, plotting, and build automation, plus a
  tkinter desktop GUI (`Tools/af_gui.py`) with live focus charts.
- Runs from flash with a 480 MHz core clock, caches enabled, raw DMA buffer in
  non-cacheable AXI SRAM, luma buffer in D2 SRAM.

## Repository layout

| Path | Contents |
|------|----------|
| `Core/` | `main.c`, interrupt handlers, newlib syscalls, board configuration |
| `MCAL/` | Clock, MPU/cache, GPIO, UART, DWT timebase, DCMI+DMA driver |
| `ECUAL/` | On-board LEDs and the motor abstraction (`motor_sim_ops`) |
| `Services/` | BT.656 luma extraction, focus metrics, capture service, sweep FSM, telemetry, CLI parser |
| `APP/` | Application state, settings, command handlers, superloop |
| `Drivers/` | Vendored STM32H7 HAL 1.11.7 and CMSIS device/core headers |
| `Tests/host/` | Host-side unit tests for the hardware-independent services |
| `Tests/tools/` | Hardware-free Python tests for the CLI and GUI host tools |
| `Tools/` | `af_capture.py`, `af_plot.py`, `af_gui.py`, `build.ps1`, GUI release build script/icon generator |
| `Docs/` | Hardware, serial-protocol and release documentation |
| `Releases/` | Packaged Windows GUI releases and SHA-256 checksums |

## Build

The project is a plain Makefile project using GNU Arm Embedded GCC. It was
built with the toolchain bundled with **STM32CubeIDE 2.2.0** (GCC 14.3.1).

### From a terminal (Windows)

The helper script locates make and GCC inside the installed STM32CubeIDE,
fixes the make `PATH` (the bundled make needs its own `sh.exe`/`rm.exe`), and
runs the build:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1 -Clean
```

If `make` and `arm-none-eabi-gcc` are already on `PATH`, or if you pass the
toolchain explicitly:

```bat
make -j8
make -j8 TOOLCHAIN=C:/path/to/arm-none-eabi/bin
make clean
```

Outputs:

```
build/NucleoH753_BT656_AF.elf
build/NucleoH753_BT656_AF.hex
build/NucleoH753_BT656_AF.bin
build/NucleoH753_BT656_AF.map
```

### STM32CubeIDE

1. **File → New → Makefile Project with Existing Code**.
2. Set *Existing Code Location* to this folder.
3. Choose *Toolchain for Indexer Settings*: **ARM Cross GCC** (or
   *MCU ARM GCC* depending on the IDE version).
4. Finish, then build with the hammer icon. The IDE supplies its toolchain on
   `PATH`; the Makefile falls back to `arm-none-eabi-gcc` when no `TOOLCHAIN`
   is given.
5. To debug, create a normal *STM32 Cortex-M C/C++ Application* debug
   configuration pointing at `build/NucleoH753_BT656_AF.elf` (ST-LINK, SWD).

`make flash` uses `STM32_Programmer_CLI` (STM32CubeProgrammer) and must be on
`PATH`. Alternatively drag the `.elf`/`.hex` into CubeProgrammer or use the
CubeIDE *Run* button.

## First run

1. Connect the camera/decoder to the DCMI pins listed in
   [Docs/HARDWARE.md](Docs/HARDWARE.md), and make sure it is configured for
   **PAL, 8-bit 4:2:2, embedded sync (BT.656), 3.3 V logic**.
2. Connect the board's ST-LINK USB cable; a virtual COM port appears.
3. Open the port at **921600 8N1** (no flow control) and press the reset
   button. You should see:

```
NUCLEO-H753ZI BT.656 focus / autofocus firmware
VERSION fw=1.0.0 built=...
CLOCK sysclk=480000000 hclk=240000000 pclk1=120000000
CAPTURE PAL 625/50 field 720x288 raw=414720B
...
SELFTEST luma=pass metric=pass sweep=pass
```

4. Check the console:

```
version
status
test
cap
```

5. Try the end-to-end autofocus path without hardware:

```
source sim
simfocus 500
af start
```

`AF,PT,...` lines are printed per point and `AF,DONE,best_pos,best_score,...`
at the end. To return to the camera:

```
source camera
```

### Host tools

Python 3 with `pyserial` is required (the Anaconda installation used here has
it). `matplotlib` is optional; `af_plot.py` always prints an ASCII chart and
the GUI draws its charts with tkinter, so PNG export is the only feature that
needs matplotlib.

The CLI tools:

```bash
python Tools/af_capture.py --list
python Tools/af_capture.py info --port COM5
python Tools/af_capture.py selftest --port COM5
python Tools/af_capture.py capture --port COM5 --count 10 --out frames.csv
python Tools/af_capture.py dump --port COM5 --out frame.pgm
python Tools/af_capture.py sweep --port COM5 --sim --out af_points.csv
python Tools/af_capture.py monitor --port COM5 --out frames.csv --duration 10
python Tools/af_plot.py af_points.csv
python Tools/af_plot.py af_points.csv --png af_curve.png
```

`--port` is optional when exactly one serial port (or an ST-LINK VCP) is
present. The sweep tool can also apply settings before starting, e.g.
`--scan 0 900 --steps 90 18 --settle 60 --avg 5 --simfocus 450`.

#### Desktop GUI

`Tools/af_gui.py` wraps the same protocol, parsing and file helpers in a
tkinter window:

```bat
python Tools/af_gui.py
python Tools/af_gui.py --port COM5
python Tools/af_gui.py --port COM5 --baud 921600
```

- **Connection bar** – port auto-detect/refresh, baud rate, `status`, and the
  on-target self-test.
- **Capture** – `cap N` with a live FRAME table and CSV output.
- **Autofocus Sweep** – source, metric, scan range, steps, settle, averaging,
  retries, and synthetic-source settings; live point table and focus chart;
  Stop (`af stop`); points CSV plus summary JSON. With source `sim` the whole
  sweep runs without a camera or motor.
- **Dump / Preview** – PGM dump with byte progress, luma preview, loading
  existing PGMs, and PNG export (no Pillow needed).
- **Monitor** – periodic FRAME telemetry with a live chart, CSV output, and
  Stop.
- **Plot** – open either CSV type, draw the chart, show the table and
  parabolic peak, and optionally export PNG through matplotlib.
- **Console** – complete activity log, raw diagnostic commands, save/clear.

The GUI and CLI share `af_capture.py` and `af_plot.py`, so command behavior and
CSV/JSON/PGM formats are identical. Hardware-free tests drive both the CLI
paths and the GUI workflows through an in-memory fake firmware; see
[Tests](#tests).

#### Standalone Windows release

The packaged v1.0.0 GUI is in `Releases/`:

```text
Releases/
  NucleoH753_AF_GUI-v1.0.0-win64.zip   # distribute this zip (single exe + docs)
  v1.0.0/NucleoH753_AF_GUI.exe         # extracted executable
  SHA256SUMS.txt
```

The executable is a PyInstaller one-file windowed build for Windows x64. It
needs no Python installation: Python 3.15, Tk 9.0, `pyserial` 3.5 and
`matplotlib` 3.11 (used for PNG chart export) are bundled. The release is not
code-signed, so SmartScreen may warn about an unknown publisher.

Rebuild the release from the repository with:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build_gui_release.ps1 `
  -Python "C:\Path\To\python.exe"
```

Use a Python with tkinter; add `-RecreateVenv` after changing the base Python.
The script creates an isolated venv under `build\release\venv`, installs the
pinned build requirements (`Tools\requirements_gui_release.txt`), runs the
host-tool tests, builds `NucleoH753_AF_GUI.exe` with the icon/version resource
(`Tools\af_gui.ico`, generated by `Tools\make_gui_icon.py`), runs a frozen-exe
smoke test (GUI startup, serial enumeration and matplotlib PNG export), and
writes the versioned folder, zip and checksums under `Releases/`. Release notes
are in `Docs\RELEASE_NOTES.md`.

## How it works

### Capture

`focus_capture_field()` arms DCMI for one field. In embedded-sync mode the
DCMI delimits the active picture with the BT.656 SAV/EAV codes, so no HSYNC or
VSYNC pins are needed. The DMA writes 103,680 32-bit words (414,720 bytes) =
one 720×288 field of `Cb Y Cr Y` pairs into `.dma_buffer` in AXI SRAM. The MPU
marks that region non-cacheable, so the CPU sees DMA data without cache
maintenance.

`bt656_extract_luma_field()` takes the odd bytes (`Y`) into the 207,360-byte
luma plane in D2 SRAM. `focus_metric_compute()` then evaluates the interior of
the ROI.

### Focus metrics

- **Tenengrad** (default): `mean(Gx² + Gy²)` over ROI interior pixels using
  3×3 Sobel operators. Reported together with `sobel_rms = sqrt(tenengrad/2)`.
- **Laplacian variance** (optional): variance of the 4-neighbour Laplacian
  over the same interior.
- Reference values: ROI mean and standard deviation of luma.

All sums are 64-bit; normalization to `double` happens once per frame. The
metric code has no HAL dependency and is covered by host tests (flat image,
analytic step edge, sharp-vs-blurred checkerboard, 64-bit overflow, ROI).

### Sweep

`focus_sweep_step()` is called from the superloop and performs at most one
move or one capture per call:

1. Move to each coarse position (`scan_min + k·coarse_step`), wait
   `settle_ms`, capture `avg_frames` fields, average their scores.
2. Take the best coarse position and sweep `best ± coarse_step` with
   `fine_step`.
3. Move to the best fine position and report the summary through `AF,DONE`.

A failed capture is retried up to `retries` times; after that the sweep ends
with `AF,ERR` and the motor stays where it is. `af stop` aborts without moving.

The default settings are 0…1000 by 100, then ±100 by 20, 40 ms settle, 3
frames averaged, 2 retries. A sweep takes roughly 3–5 s with a live camera
(depends on capture latency and metric time); the simulated source is faster.

### Motor abstraction

`ECUAL/Inc/motor.h` defines a tiny vtable:

```c
typedef struct {
  int  (*init)(void *ctx, int32_t min, int32_t max);
  int  (*move_to)(void *ctx, int32_t position);
  int  (*position)(void *ctx);
  bool (*ready)(void *ctx);
  const char *name;
} motor_ops_t;
```

`motor_init(&motor, &motor_sim_ops, ...)` selects the backend. To drive real
hardware, implement the four operations (for example around a STEP/DIR timer
and a limit switch) and pass that ops table in `app_init()`; nothing in
`focus_sweep.c` changes.

## Memory usage

From the current `-O2` build:

| Region | Used | Size | Notes |
|--------|------|------|-------|
| FLASH | 46,784 B (2.23 %) | 2 MB | code, vectors, rodata |
| DTCM | 85,352 B (65.12 %) | 128 KB | data/bss + 8 KB stack + 512 B heap + 72 KB metric self-test buffers |
| D2 SRAM | 207,360 B (70.31 %) | 288 KB | luma plane 720×288 |
| AXI SRAM | 414,720 B (79.10 %) | 512 KB | raw BT.656 field, non-cacheable |

The self-test arrays in `focus_metric.c` (two 192×192 planes) are the largest
DTCM consumers; they can be reduced if more stack/RAM headroom is needed.

## Tests

Host tests (Windows, Visual Studio toolchain):

```bat
Tests\host\run_host_tests.bat
```

Expected output:

```
built-in self-tests: luma=pass metric=pass sweep=pass
ALL HOST TESTS PASSED
```

Python host-tool tests (CLI and tkinter GUI, simulated firmware, no board):

```bat
python Tests/tools/test_host_tools.py
```

Expected final line: `OK`. The GUI tests are skipped automatically if tkinter
cannot open a window. The standalone release build runs the same suite in its
build venv before packaging.

On-target, the same self-tests run at boot and via the `test` command. The
sweep self-test also runs a complete synthetic sweep and checks the peak
position.

## Assumptions and limitations

- **Video format:** PAL 625/50 interlaced field, 720×288 active luma, 8-bit
  BT.656 embedded sync. NTSC (720×240) or progressive sources need changes in
  `Core/Inc/app_config.h` and the capture length.
- **Decoder setup:** the firmware does not configure the camera/decoder over
  SCCB/I2C and does not generate XCLK. The source must boot already set to
  PAL BT.656 with a valid pixel clock.
- **Sync codes/polarity:** `FSC/FEC/LSC/LEC`, unmask values, and PIXCLK edge
  are compile-time settings. If the image is shifted/noisy, verify them
  against the transmitter datasheet (see `Docs/HARDWARE.md`).
- **Motor:** simulated backend only until real hardware is wired.
- **No persistence:** settings return to defaults on reset.
- **Dump cost:** a PGM dump is ~207 KB; at 921600 baud it blocks the console
  for about 2.3 s. Do not send commands while a dump is in progress.
- **No RTOS:** bare-metal superloop; capture and metric computation are
  blocking for a few milliseconds per frame.
- **No hardware validation yet:** no ST-LINK board/camera was attached during
  development. The build, host tests, and synthetic sweep have been verified.

See [Docs/HARDWARE.md](Docs/HARDWARE.md) for wiring, clocking, and bring-up,
and [Docs/PROTOCOL.md](Docs/PROTOCOL.md) for the exact serial formats.
