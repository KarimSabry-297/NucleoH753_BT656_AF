<div align="center">

# 🎯 NUCLEO-H753ZI BT.656 Autofocus

**DCMI focus scoring and coarse-to-fine motor autofocus on an STM32H753ZI — with a desktop GUI and CLI host tools.**

[![MCU](https://img.shields.io/badge/MCU-STM32H753ZI-03234B?style=for-the-badge)](#at-a-glance)
[![Board](https://img.shields.io/badge/Board-NUCLEO--H753ZI-1f6feb?style=for-the-badge)](Docs/HARDWARE.md)
[![Video](https://img.shields.io/badge/Video-PAL%20BT.656%20720x288-0e8a7d?style=for-the-badge)](#how-it-works)
[![Core](https://img.shields.io/badge/Core-480%20MHz-f59e0b?style=for-the-badge)](#memory)
[![GUI Release](https://img.shields.io/badge/GUI%20Release-v1.0.0-2ea043?style=for-the-badge&logo=windows&logoColor=white)](#release)
[![Host Tools](https://img.shields.io/badge/Host%20Tools-Python%20%2B%20Tkinter-3776ab?style=for-the-badge&logo=python&logoColor=white)](#desktop-gui)
[![Doxygen Docs](https://img.shields.io/badge/Docs-Doxygen%20%2F%20GitHub%20Pages-0e8a7d?style=for-the-badge&logo=readthedocs&logoColor=white)](https://karimsabry-297.github.io/NucleoH753_BT656_AF/)

[✨ Features](#features) · [🧠 How it works](#how-it-works) · [🖥️ Desktop GUI](#desktop-gui) · [📦 Release](#release) · [🔨 Build](#build) · [🧪 Tests](#tests) · [📚 Docs](#documentation)

</div>

<p align="center">
  <img src="Docs/images/gui-sweep.png" alt="NUCLEO-H753ZI BT.656 Autofocus Console showing a simulated autofocus sweep" width="920">
  <br>
  <sub><strong>Autofocus Console v1.0.0</strong> — simulated sweep with live focus curve, coarse/fine points, parabolic peak estimate, CSV/JSON export, and connection bar.</sub>
</p>

> **What it does:** capture a PAL 625/50 BT.656 field with the STM32H753ZI's internal DCMI + DMA, extract its 720×288 luma plane, score focus inside a region of interest, and locate the sharpest motor position with a coarse-to-fine autofocus sweep. No external capture FPGA required.

---

<a id="features" name="features"></a>

## ✨ Features

- 🎥 **One-shot field capture** — PAL 625/50 interlaced field, 720×288 luma, 8-bit BT.656 embedded sync, internal DCMI + DMA2 Stream 3, 414,720-byte raw buffer.
- 🎯 **Two focus metrics** — **Tenengrad/Sobel** (default) and optional **Laplacian variance**, evaluated over a configurable ROI (central 50% by default).
- 🔁 **Non-blocking autofocus sweep** — coarse scan then fine scan (default 0…1000 by 100, then ±100 by 20), frame averaging, settle delay, per-point retries, and a final move to the best position.
- 🧱 **Clean layered firmware** — `MCAL → ECUAL → Services → APP`, with metric and sweep logic independent of the HAL and covered by host tests.
- 🔌 **Line-oriented UART console** — USART3 VCP at **921600 baud**, human-readable status, CSV-friendly `FRAME` / `AF` telemetry, and binary **PGM** frame dumps.
- 🧪 **Synthetic video source** — `source sim` generates a Lorentzian score peak so the full autofocus path can run without a camera or motor.
- 🖥️ **Desktop GUI + CLI** — tkinter Autofocus Console with live charts, PGM preview, telemetry monitor, and plot export, plus scriptable `af_capture.py` / `af_plot.py` tools.
- 📦 **Standalone Windows release** — one-file `NucleoH753_AF_GUI.exe` with Python, Tk, pyserial, and matplotlib bundled; no Python install needed on the target PC.
- ⚡ **Flash-ready firmware** — 480 MHz SYSCLK, caches enabled, raw DMA buffer in non-cacheable AXI SRAM, luma plane in D2 SRAM.

### At a glance

| | |
|---|---|
| **Target** | NUCLEO-H753ZI (STM32H753ZIT6, MB1137) |
| **Video input** | PAL 625/50 field, 720×288 active luma, 8-bit BT.656 embedded sync, 3.3 V logic |
| **Capture path** | DCMI → DMA2 Stream 3 → AXI SRAM (`414,720 B`) → luma extraction → D2 SRAM (`207,360 B`) |
| **Focus metrics** | Tenengrad/Sobel `mean(Gx² + Gy²)` (default), Laplacian variance (optional), ROI luma mean/std |
| **Motor interface** | `motor_ops_t` vtable in ECUAL; simulated backend included, real step/dir backend can be dropped in |
| **Host link** | ST-LINK VCP / USART3, 921600 baud, 8N1, no flow control |
| **Firmware build** | GNU Arm Embedded GCC + Makefile (tested with STM32CubeIDE 2.2.0 / GCC 14.3.1) |

---

<a id="how-it-works" name="how-it-works"></a>

## 🧠 How it works

```mermaid
flowchart LR
    CAM["BT.656 source<br/>PAL 625/50 · 8-bit YCbCr"] --> DCMI["DCMI<br/>embedded sync"]
    DCMI -->|"DMA2 Stream 3"| RAW[".dma_buffer · AXI SRAM<br/>414,720 B · non-cacheable"]
    RAW --> LUMA[".luma_buffer · D2 SRAM<br/>720×288 luma · 207,360 B"]
    LUMA --> ROI["ROI interior<br/>central 50% default"]
    ROI --> METRIC["Tenengrad / Sobel<br/>or Laplacian variance"]
    METRIC --> SWEEP["Coarse → fine sweep<br/>averaging · settle · retries"]
    SWEEP --> MOTOR["Motor abstraction<br/>sim backend today"]
    SWEEP --> VCP["USART3 VCP<br/>921600 8N1"]
    VCP --> HOST["Desktop GUI<br/>CLI + plot tools"]

    classDef input fill:#fef3c7,stroke:#f59e0b,color:#111827;
    classDef cpu fill:#dbeafe,stroke:#2563eb,color:#111827;
    classDef mem fill:#ccfbf1,stroke:#0d9488,color:#111827;
    classDef algo fill:#ede9fe,stroke:#7c3aed,color:#111827;
    classDef host fill:#dcfce7,stroke:#16a34a,color:#111827;
    class CAM input;
    class DCMI,SWEEP,MOTOR cpu;
    class RAW,LUMA,ROI mem;
    class METRIC algo;
    class VCP,HOST host;
```

### 📷 Capture

`focus_capture_field()` arms DCMI for one field. In embedded-sync mode the DCMI delimits the active picture with the BT.656 SAV/EAV codes, so no HSYNC or VSYNC pins are needed. DMA writes 103,680 32-bit words (414,720 bytes) — one 720×288 field of `Cb Y Cr Y` pairs — into `.dma_buffer` in AXI SRAM. The MPU marks that region non-cacheable, so the CPU sees DMA data without cache maintenance.

`bt656_extract_luma_field()` copies the odd bytes (`Y`) into the 207,360-byte luma plane in D2 SRAM. `focus_metric_compute()` then evaluates the interior of the ROI.

### 🎯 Focus metrics

| Metric | Formula | Notes |
|---|---|---|
| **Tenengrad / Sobel** (default) | `mean(Gx² + Gy²)` | 3×3 Sobel operators over ROI interior; also reports `sobel_rms = sqrt(tenengrad / 2)` |
| **Laplacian variance** (optional) | variance of 4-neighbour Laplacian | Same ROI interior, selected with `metric laplacian` |

Reference values `mean_luma` and `std_luma` are reported alongside every score. All accumulators are 64-bit; normalization to `double` happens once per frame. The metric code has no HAL dependency and is covered by host tests (flat image, analytic step edge, sharp-vs-blurred checkerboard, 64-bit overflow, ROI).

### 🔁 Sweep state machine

`focus_sweep_step()` is called from the superloop and performs at most one move or one capture per call:

1. **Coarse pass** — move to each position (`scan_min + k·coarse_step`), wait `settle_ms`, capture `avg_frames` fields, average their scores.
2. **Fine pass** — take the best coarse position and sweep `best ± coarse_step` with `fine_step`.
3. **Finish** — move to the best fine position and report the summary through `AF,DONE`.

A failed capture is retried up to `retries` times; after that the sweep ends with `AF,ERR` and the motor stays where it is. `af stop` aborts without moving.

Defaults: `0…1000` by `100`, then `±100` by `20`, `40 ms` settle, `3` frames averaged, `2` retries. A sweep takes roughly 3–5 s with a live camera (depending on capture latency and metric time); the simulated source is faster.

### ⚙️ Motor abstraction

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

`motor_init(&motor, &motor_sim_ops, ...)` selects the backend. To drive real hardware, implement the four operations (for example around a STEP/DIR timer and a limit switch) and pass that ops table in `app_init()` — nothing in `focus_sweep.c` changes.

---

<a id="quick-start" name="quick-start"></a>

## 🚀 Quick start

### 1. Flash the firmware

Build with the STM32CubeIDE-bundled toolchain or plain `make` ([Build](#build)), then flash `build/NucleoH753_BT656_AF.elf` / `.hex` with STM32CubeProgrammer or CubeIDE.

### 2. Wire and power the video source

Connect the camera/decoder to the DCMI pins listed in **[Docs/HARDWARE.md](Docs/HARDWARE.md)** and make sure it boots configured for **PAL, 8-bit 4:2:2, embedded sync (BT.656), 3.3 V logic**.

### 3. Open the serial console

Connect the board's ST-LINK USB cable, open the virtual COM port at **921600 8N1** (no flow control), and press reset. You should see:

```text
NUCLEO-H753ZI BT.656 focus / autofocus firmware
VERSION fw=1.0.0 built=...
CLOCK sysclk=480000000 hclk=240000000 pclk1=120000000
CAPTURE PAL 625/50 field 720x288 raw=414720B
...
SELFTEST luma=pass metric=pass sweep=pass
```

Try these commands:

```text
version
status
test
cap
```

### 4. Try autofocus without hardware

The synthetic source lets you exercise the complete sweep path before wiring a camera or motor:

```text
source sim
simfocus 500
af start
```

`AF,PT,...` lines stream per point and finish with `AF,DONE,best_pos,best_score,...`. Return to the real camera with:

```text
source camera
```

> [!TIP]
> The desktop GUI can run the same synthetic sweep from its **Autofocus Sweep** tab — just choose source `sim` and press **Start Sweep**.

---

<a id="desktop-gui" name="desktop-gui"></a>

## 🖥️ Desktop GUI & host tools

### Standalone Windows app (recommended)

The v1.0.0 release is a single-file Windows x64 executable with no Python installation required:

```text
Releases/
├── NucleoH753_AF_GUI-v1.0.0-win64.zip   # distribute this zip
├── SHA256SUMS.txt
└── v1.0.0/
    ├── NucleoH753_AF_GUI.exe            # windowed one-file executable
    ├── README.txt
    ├── RELEASE_NOTES.md
    └── SHA256SUMS.txt
```

- **Bundled runtime:** Python 3.15.3, Tk 9.0, `pyserial` 3.5, `matplotlib` 3.11.2
- **Launch:** double-click `NucleoH753_AF_GUI.exe`, or pass arguments:
  ```bat
  NucleoH753_AF_GUI.exe --port COM5
  NucleoH753_AF_GUI.exe --port COM5 --baud 921600
  ```
- **Unsigned build:** Windows SmartScreen may show an “Unknown publisher” warning. Verify `SHA256SUMS.txt` if desired.
- **Version metadata:** `ProductVersion 1.0.0`, `FileVersion 1.0.0.0`, custom multi-resolution icon.

> [!NOTE]
> `Releases/` is generated build output and is git-ignored. Attach the zip to a GitHub Release when publishing the repository.

### Run from source

Python 3 with `pyserial` is required; `matplotlib` is optional for PNG chart export in the Plot tab. The GUI itself uses only tkinter for its live charts and PGM preview.

```bat
python Tools/af_gui.py
python Tools/af_gui.py --port COM5
python Tools/af_gui.py --port COM5 --baud 921600
```

### GUI tour

| Tab | What you can do |
|---|---|
| 🔌 **Connection bar** | Auto-detect/refresh COM ports, set baud rate, run firmware `status` and on-target self-test |
| 📸 **Capture** | Capture 1–20 fields (`cap N`), live FRAME table, save CSV, send to Plot |
| 🎯 **Autofocus Sweep** | Configure source, metric, range, steps, settle, averaging, retries, simulation focus/noise; watch the point table and focus chart update live; Stop via `af stop`; save points CSV + summary JSON |
| 🖼️ **Dump / Preview** | Fetch a PGM luma dump with byte progress, preview it on a resizable canvas (no Pillow needed), load existing `.pgm`, export PNG preview |
| 📊 **Monitor** | Stream periodic FRAME telemetry, record CSV, live chart, Stop turns streaming off |
| 📈 **Plot** | Open sweep or frame CSVs, view the tkinter chart, table and parabolic peak estimate, export PNG via matplotlib |
| 📝 **Console** | Full timestamped activity log, raw diagnostic commands, save/clear log |

With source `sim` the entire sweep runs without a camera or motor. The GUI, CLI, and plot tools share protocol, parsing and file-format code, so outputs are identical.

### Command-line tools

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

`--port` is optional when exactly one serial port (or an ST-LINK VCP) is present. The sweep tool can apply settings before starting, e.g. `--scan 0 900 --steps 90 18 --settle 60 --avg 5 --simfocus 450`.

---

<a id="release" name="release"></a>

## 📦 Standalone release build

Rebuild the Windows GUI release with the included script:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build_gui_release.ps1 `
  -Python "C:\Path\To\python.exe"
```

Use a Python installation with tkinter; add `-RecreateVenv` after changing the base Python. The script:

1. Creates an isolated virtual environment under `build\release\venv` and installs pinned requirements (`Tools\requirements_gui_release.txt`).
2. Runs `py_compile` and the full host-tool test suite.
3. Builds `NucleoH753_AF_GUI.exe` with PyInstaller 6.22.3 (`--onefile --windowed`), the custom icon (`Tools/af_gui.ico`, generated by `Tools/make_gui_icon.py`), and version resource (`Tools/af_gui_version_info.txt`).
4. Smoke-tests the frozen executable: GUI startup, serial port enumeration, bundled matplotlib PNG export, clean shutdown.
5. Packages `Releases/v1.0.0/` plus `Releases/NucleoH753_AF_GUI-v1.0.0-win64.zip` with `SHA256SUMS.txt` files.

Release details and verification scope are in **[Docs/RELEASE_NOTES.md](Docs/RELEASE_NOTES.md)**.

---

<a id="build" name="build"></a>

## 🔨 Build firmware

The project is a plain Makefile project using GNU Arm Embedded GCC, built with the toolchain bundled with **STM32CubeIDE 2.2.0** (GCC 14.3.1).

### From a terminal (Windows)

The helper script locates make and GCC inside the installed STM32CubeIDE, fixes the make `PATH` (the bundled make needs its own `sh.exe` / `rm.exe`), and runs the build:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1 -Clean
```

If `make` and `arm-none-eabi-gcc` are already on `PATH`, or if you pass the toolchain explicitly:

```bat
make -j8
make -j8 TOOLCHAIN=C:/path/to/arm-none-eabi/bin
make clean
```

**Outputs:**

```text
build/NucleoH753_BT656_AF.elf
build/NucleoH753_BT656_AF.hex
build/NucleoH753_BT656_AF.bin
build/NucleoH753_BT656_AF.map
```

### STM32CubeIDE

1. **File → New → Makefile Project with Existing Code**.
2. Set *Existing Code Location* to this folder.
3. Choose *Toolchain for Indexer Settings*: **ARM Cross GCC** (or *MCU ARM GCC* depending on the IDE version).
4. Finish, then build with the hammer icon. The IDE supplies its toolchain on `PATH`; the Makefile falls back to `arm-none-eabi-gcc` when no `TOOLCHAIN` is given.
5. To debug, create a normal *STM32 Cortex-M C/C++ Application* debug configuration pointing at `build/NucleoH753_BT656_AF.elf` (ST-LINK, SWD).

`make flash` uses `STM32_Programmer_CLI` (STM32CubeProgrammer) and must be on `PATH`. Alternatively drag the `.elf` / `.hex` into CubeProgrammer or use the CubeIDE *Run* button.

---

<a id="architecture" name="architecture"></a>

## 🗂️ Repository layout

| Path | Contents |
|---|---|
| `Core/` | `main.c`, interrupt handlers, newlib syscalls, board configuration |
| `MCAL/` | Clock, MPU/cache, GPIO, UART, DWT timebase, DCMI + DMA driver |
| `ECUAL/` | On-board LEDs and the motor abstraction (`motor_sim_ops`) |
| `Services/` | BT.656 luma extraction, focus metrics, capture service, sweep FSM, telemetry, CLI parser |
| `APP/` | Application state, settings, command handlers, superloop |
| `Drivers/` | Vendored STM32H7 HAL 1.11.7 and CMSIS device/core headers |
| `Tests/host/` | Host-side unit tests for the hardware-independent services |
| `Tests/tools/` | Hardware-free Python tests for the CLI and GUI host tools |
| `Tools/` | `af_capture.py`, `af_plot.py`, `af_gui.py`, firmware + GUI release build scripts, Doxygen build helper, icon generator |
| `Docs/` | Hardware guide, protocol reference, release notes, Doxygen pages (`Docs/doxygen/`), README screenshot |
| `.github/workflows/` | `docs.yml` — builds Doxygen HTML and deploys it to GitHub Pages |
| `Doxyfile` | Doxygen 1.18.0 configuration for the embedded firmware API documentation |
| `Releases/` | Generated Windows GUI releases and SHA-256 checksums (git-ignored) |

---

<a id="memory" name="memory"></a>

## 💾 Memory usage

From the current `-O2` build:

| Region | Used | Capacity | Load | Notes |
|---|---:|---:|---:|---|
| **FLASH** | 46,784 B | 2 MB | 2.23% | code, vectors, rodata |
| **DTCM** | 85,352 B | 128 KB | 65.12% | data/bss + 8 KB stack + 512 B heap + 72 KB metric self-test buffers |
| **D2 SRAM** | 207,360 B | 288 KB | 70.31% | luma plane 720×288 |
| **AXI SRAM** | 414,720 B | 512 KB | 79.10% | raw BT.656 field, non-cacheable |

The self-test arrays in `focus_metric.c` (two 192×192 planes) are the largest DTCM consumers; they can be reduced if more stack/RAM headroom is needed.

---

<a id="tests" name="tests"></a>

## 🧪 Tests

| Suite | Command | Scope |
|---|---|---|
| **Firmware host tests** | `Tests\host\run_host_tests.bat` | luma extraction, focus metrics, ROI, 64-bit overflow, sweep FSM and built-in self-tests (Visual Studio toolchain on Windows) |
| **Host tool tests** | `python Tests\tools\test_host_tools.py` | CLI helpers plus real-Tk GUI workflows against an in-memory fake firmware: capture, sweep, stop, dump/preview, monitor, plotting, console |

Firmware host test expected output:

```text
built-in self-tests: luma=pass metric=pass sweep=pass
ALL HOST TESTS PASSED
```

Python host-tool tests expected final line: `OK`. GUI tests are skipped automatically if tkinter cannot open a window. The standalone release build runs the same suite in its build venv before packaging.

On-target, the same self-tests run at boot and via the `test` command. The sweep self-test also runs a complete synthetic sweep and checks the peak position.

---

<a id="limitations" name="limitations"></a>

## ⚠️ Assumptions & limitations

> [!WARNING]
> No ST-LINK board, camera, or real motor was attached during development. The build, host tests, GUI frozen-exe smoke test, and synthetic sweep have been verified; real hardware capture and motion still need validation on your setup.

- **Video format:** PAL 625/50 interlaced field, 720×288 active luma, 8-bit BT.656 embedded sync. NTSC (720×240) or progressive sources need changes in `Core/Inc/app_config.h` and the capture length.
- **Decoder setup:** the firmware does not configure the camera/decoder over SCCB/I2C and does not generate XCLK. The source must boot already set to PAL BT.656 with a valid pixel clock.
- **Sync codes/polarity:** `FSC/FEC/LSC/LEC`, unmask values, and PIXCLK edge are compile-time settings. If the image is shifted/noisy, verify them against the transmitter datasheet (see [Docs/HARDWARE.md](Docs/HARDWARE.md)).
- **Motor:** simulated backend only until real hardware is wired.
- **No persistence:** settings return to defaults on reset.
- **Dump cost:** a PGM dump is ~207 KB; at 921600 baud it blocks the console for about 2.3 s. Do not send commands while a dump is in progress.
- **No RTOS:** bare-metal superloop; capture and metric computation are blocking for a few milliseconds per frame.
- **Release signing:** the standalone GUI executable is unsigned, so SmartScreen may warn on first launch.

---

<a id="documentation" name="documentation"></a>

## 📚 Documentation

| Document | What's inside |
|---|---|
| **[API documentation (GitHub Pages)](https://karimsabry-297.github.io/NucleoH753_BT656_AF/)** | Doxygen-generated source reference for every layer (Core, MCAL, ECUAL, Services, APP), architecture/data-flow guide, hardware and protocol pages |
| **[Docs/HARDWARE.md](Docs/HARDWARE.md)** | Board pinout, ST-LINK MCO clocking, BT.656 source requirements, wiring and bring-up |
| **[Docs/PROTOCOL.md](Docs/PROTOCOL.md)** | Serial protocol, CLI commands, telemetry, FRAME/AF formats, PGM dump, CSV/JSON schemas |
| **[Docs/RELEASE_NOTES.md](Docs/RELEASE_NOTES.md)** | v1.0.0 GUI release highlights, packaging, verification and known limitations |

The API site is rebuilt from `Doxyfile` and `Docs/doxygen/` on every push to `main` by `.github/workflows/docs.yml` and published with GitHub Pages. To preview it locally:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build_docs.ps1 -Open
```

The HTML is written to `build/doxygen/html/index.html`. The workflow pins Doxygen 1.18.0 and requires **Settings → Pages → Build and deployment → Source = GitHub Actions** once on the repository.

<div align="center">
<br>
<sub>STM32H753ZI · DCMI + DMA · BT.656 · Tenengrad / Laplacian autofocus · tkinter GUI · Windows standalone release</sub>
</div>
