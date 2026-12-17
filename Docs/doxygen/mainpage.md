# NUCLEO-H753ZI BT.656 Autofocus Firmware

**DCMI + DMA focus scoring and coarse-to-fine motor autofocus on an STM32H753ZI — with a standalone desktop GUI and CLI host tools.**

![Autofocus Console v1.0.0 showing a simulated sweep](gui-sweep.png)

> **What it does:** capture a PAL 625/50 BT.656 field with the STM32H753ZI's internal DCMI + DMA, extract its 720×288 luma plane, score focus inside a region of interest, and locate the sharpest motor position with a coarse-to-fine autofocus sweep. No external capture FPGA is required.

## Documentation map

| Page | What it covers |
|---|---|
| @ref architecture "Architecture & data flow" | Layer stack, boot sequence, memory map, capture pipeline, metrics and sweep FSM |
| @ref hardware "Hardware & pinout" | Board setup, clock tree, DCMI/UART/LED pins, embedded sync codes and video assumptions |
| @ref protocol "Serial protocol & host tools" | UART settings, CLI commands, telemetry records, PGM dump and GUI/CLI tools |
| @ref build_test "Build, test & release" | Firmware build, Doxygen build, host tests, GUI release packaging and CI |

## At a glance

| Item | Value |
|---|---|
| **Target** | NUCLEO-H753ZI (STM32H753ZIT6, MB1137) |
| **Video input** | PAL 625/50 interlaced field, 720×288 active luma, 8-bit BT.656 embedded sync, 3.3 V logic |
| **Capture path** | DCMI → DMA2 Stream 3 → AXI SRAM (414,720 B, non-cacheable) → luma in D2 SRAM (207,360 B) |
| **Focus metrics** | Tenengrad / Sobel `mean(Gx² + Gy²)` (default) and optional Laplacian variance |
| **Default ROI** | Central 50%: `x=180, y=72, w=360, h=144` (gradient interior 358×142) |
| **Default sweep** | Coarse 0…1000 by 100, then fine ±100 by 20 around the best coarse point |
| **Frame quality** | 3 frames averaged per point, 40 ms settle, 2 measurement retries |
| **Motor backend** | `motor_backend_ops_t` vtable; simulated backend today, real step/dir backend can be dropped in |
| **Host link** | USART3 VCP (ST-LINK), 921600 baud, 8N1, no flow control |
| **Firmware toolchain** | GNU Arm Embedded GCC + Makefile (STM32CubeIDE 2.2.0 / GCC 14.3.1 verified) |
| **GUI release** | Windows x64 one-file `NucleoH753_AF_GUI.exe` v1.0.0 |

## Architecture at a glance

```mermaid
flowchart LR
    CAM["BT.656 source<br/>PAL 625/50 · 8-bit"] --> DCMI["DCMI<br/>embedded sync"]
    DCMI -->|"DMA2 Stream 3"| RAW[".dma_buffer · AXI SRAM<br/>414,720 B · non-cacheable"]
    RAW --> LUMA[".luma_buffer · D2 SRAM<br/>720×288 luma · 207,360 B"]
    LUMA --> ROI["ROI interior<br/>central 50% default"]
    ROI --> METRIC["Tenengrad / Sobel<br/>or Laplacian variance"]
    METRIC --> SWEEP["Coarse → fine sweep<br/>average · settle · retries"]
    SWEEP --> MOTOR["Motor abstraction<br/>sim backend today"]
    SWEEP --> VCP["USART3 VCP<br/>921600 8N1"]
    VCP --> HOST["Desktop GUI<br/>CLI + plot tools"]
```

## Firmware layers

| Layer | Module groups | Responsibility |
|---|---|---|
| **APP** | @ref app_core, @ref app_internal | Settings, autofocus glue, streaming, UART command handlers, superloop |
| **Services** | @ref bt656_luma, @ref focus_metric, @ref focus_capture, @ref focus_sweep, @ref cli, @ref telemetry | Hardware-independent signal processing, capture orchestration, FSM, parsing and formatting |
| **ECUAL** | @ref bsp_led, @ref motor | Board LED access and the generic motor contract with simulated backend |
| **MCAL** | @ref mcal_clock, @ref mcal_mpu, @ref mcal_gpio, @ref mcal_time, @ref mcal_uart, @ref mcal_dcmi | STM32H7 clock tree, MPU/caches, GPIO, DWT/SysTick, VCP UART, DCMI + DMA2 |
| **Core** | @ref core | Reset entry, startup/interrupt vectors, newlib stubs, board and HAL configuration |

The firmware is deliberately split so that the video-processing and autofocus logic has **no HAL dependency** and is covered by host tests in [Tests/host](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/tree/main/Tests/host).

## Key features

- **One-shot field capture** — DCMI embedded-sync mode 1, DMA2 Stream 3, 103,680 32-bit words (414,720 bytes) into non-cacheable AXI SRAM; raw `Cb Y Cr Y` pairs with luma extracted at odd byte offsets.
- **Two focus metrics** — Tenengrad/Sobel gradient energy (default) and 4-neighbour Laplacian variance (optional), all accumulated in 64-bit integers and normalised once per frame.
- **Non-blocking coarse-to-fine sweep** — the @ref focus_sweep state machine advances one move or one capture per superloop call, with frame averaging, settle delay, retries and a final move to the best fine position.
- **Hardware-free simulation** — `source sim` replaces capture with a Lorentzian score peak so the full autofocus path runs without a camera or motor.
- **Extensible motor layer** — the sweep only sees @ref focus_sweep_io_t callbacks; implement @ref motor_backend_ops_t for a real stepper/servo and pass it to @ref motor_init.
- **Line-oriented UART console** — human-readable `STATUS`, CSV-friendly `FRAME` / `AF` records, binary PGM dump and optional periodic streaming.

## Quick start

```text
# Flash build/NucleoH753_BT656_AF.elf or .hex, open the ST-LINK VCP at 921600 8N1
version
status
test

# Run the complete autofocus sweep with the synthetic source:
source sim
simfocus 500
af start
```

Serial output while the sweep runs:

```text
AF,START,0,1000,100,20,40,3,tenengrad
AF,PT,coarse,1/11,0,27.123
...
AF,PT,fine,11/11,600,981.482
AF,DONE,560,997.421,500,986.104,11,11,4120
```

See @ref protocol for the complete command table and record formats.

## Build and test

```powershell
# Firmware (GNU Arm Embedded GCC via STM32CubeIDE toolchain)
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1

# Firmware host unit tests (Visual Studio C compiler)
Tests\host\run_host_tests.bat

# Host tool tests (Python 3 + tkinter + pyserial)
python Tests\tools\test_host_tools.py

# Doxygen HTML (output in build/doxygen/html)
doxygen Doxyfile
```

See @ref build_test for Doxygen installation, CI/Pages deployment and the standalone Windows GUI release.

## Hardware status

> **Warning:** No ST-LINK board, camera or real motor was attached during development. Builds, host tests, the frozen GUI smoke test and the synthetic sweep are verified; real DCMI capture and physical motor motion still need validation on hardware. The release executable is unsigned, so Windows SmartScreen may show an "Unknown publisher" warning.

## Repository links

- [GitHub repository](https://github.com/KarimSabry-297/NucleoH753_BT656_AF)
- [README](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/README.md)
- [Hardware guide](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/HARDWARE.md)
- [Serial protocol reference](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/PROTOCOL.md)
- [Release notes](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/RELEASE_NOTES.md)
