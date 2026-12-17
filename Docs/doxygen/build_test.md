# Build, test & release {#build_test}

Everything in this repository can be built and tested from a clean checkout. The generated Doxygen HTML is published to GitHub Pages by the `Deploy Doxygen documentation` workflow.

## Firmware build

The firmware is a plain Makefile project using GNU Arm Embedded GCC. The helper script finds the compiler and make bundled with STM32CubeIDE 2.2.0 (or pass a toolchain explicitly):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build.ps1 -Clean
```

If `make` and `arm-none-eabi-gcc` are on `PATH`:

```bash
make -j8
make -j8 TOOLCHAIN=/path/to/arm-none-eabi/bin
make clean
```

Outputs in `build/`:

| File | Purpose |
|---|---|
| `NucleoH753_BT656_AF.elf` | Debuggable ELF, flash via ST-LINK/CubeProgrammer |
| `NucleoH753_BT656_AF.hex` | Intel HEX image |
| `NucleoH753_BT656_AF.bin` | Raw binary image |
| `NucleoH753_BT656_AF.map` | Linker map |

`make flash` uses `STM32_Programmer_CLI` (STM32CubeProgrammer) if it is on `PATH`. STM32CubeIDE can import the folder with **File → New → Makefile Project with Existing Code**.

Reference memory usage from the `-O2` build:

| Region | Used | Capacity | Load |
|---|---:|---:|---:|
| FLASH | 46,784 B | 2 MB | 2.23% |
| DTCM | 85,352 B | 128 KB | 65.12% |
| D2 SRAM | 207,360 B | 288 KB | 70.31% |
| AXI SRAM | 414,720 B | 512 KB | 79.10% |

## Doxygen documentation

The documentation is generated from:

- `Docs/doxygen/mainpage.md` — main landing page
- `Docs/doxygen/architecture.md`, `hardware.md`, `protocol.md`, `build_test.md` — guide pages
- `Docs/doxygen/groups.dox` — top-level module groups
- `Docs/doxygen/custom.css` — light customization of the Doxygen theme
- Doxygen comments in `Core/`, `MCAL/`, `ECUAL/`, `Services/` and `APP/` headers/sources

Build locally with Doxygen 1.18.0 (the version pinned in CI):

```powershell
# Windows helper: looks for doxygen.exe on PATH or pass -Doxygen
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build_docs.ps1

# or directly (create the output directory first on a clean checkout)
mkdir -p build/doxygen
doxygen Doxyfile
```

The output is written to `build/doxygen/html/index.html` (ignored by git). The configuration uses `GENERATE_HTML = YES`, `GENERATE_LATEX = NO`, `HAVE_DOT = NO` (no Graphviz dependency) and client-side Mermaid rendering for diagrams. Open `index.html` directly in a browser; all assets and the README screenshot are self-contained apart from the Mermaid JavaScript CDN.

### GitHub Actions deployment

`.github/workflows/docs.yml` builds the docs on every push to `main` and via manual `workflow_dispatch`, then deploys the HTML artifact to GitHub Pages:

1. **build** job — checkout, install Doxygen 1.18.0, run `doxygen Doxyfile`, upload `build/doxygen/html` with `actions/upload-pages-artifact`.
2. **deploy** job — deploy the artifact with `actions/deploy-pages` into the `github-pages` environment.

The published site URL is:

```text
https://karimsabry-297.github.io/NucleoH753_BT656_AF/
```

**One-time repository setup:** in GitHub, open **Settings → Pages → Build and deployment** and set **Source** to **GitHub Actions**. No `gh-pages` branch is needed; every push to `main` triggers a fresh build.

## Firmware host tests

Hardware-independent service logic is tested on the host with the Visual Studio C toolchain:

```bat
Tests\host\run_host_tests.bat
```

Expected final line:

```text
ALL HOST TESTS PASSED
```

The suite covers luma extraction, focus metrics (flat/step/blur/ROI/64-bit overflow), the sweep state machine and built-in self-tests. On-target, the same self-tests run at boot and through `test`.

## Host tool tests

The Python test suite exercises CLI helpers and real-Tk GUI workflows against an in-memory fake firmware link (`FakeFirmwareLink`-style `link_factory`), so no serial port or board is needed:

```bash
python Tests/tools/test_host_tools.py
```

15 tests cover capture, sweep, stop, dump/preview, monitor, plotting, console and GUI smoke behavior. Requirements: Python 3 with `tkinter` and `pyserial`; `matplotlib` is optional for PNG export. GUI tests are skipped automatically if Tk cannot open a window. Expected final line: `OK`.

## Standalone Windows GUI release

The v1.0.0 release is a single unsigned windowed executable built with PyInstaller 6.22.3 from Python 3.15.3, bundling Tk 9.0, `pyserial` 3.5 and `matplotlib` 3.11.2:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Tools\build_gui_release.ps1 `
  -Python "C:\Path\To\python.exe"
```

The script creates `build\release\venv`, validates the sources, runs the 15-test suite, builds `NucleoH753_AF_GUI.exe` with the custom icon (`Tools/af_gui.ico`) and version resource (`Tools/af_gui_version_info.txt`), smoke-tests the frozen executable and packages `Releases\v1.0.0\` plus `Releases\NucleoH753_AF_GUI-v1.0.0-win64.zip` with SHA-256 checksums. `Releases/` and `build/` are git-ignored; attach the zip to a GitHub Release when publishing. Details are in [Docs/RELEASE_NOTES.md](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/RELEASE_NOTES.md).

## Toolchain & build details

- Uses the vendored STM32CubeH7 HAL and CMSIS under `Drivers/`; no package manager download is needed.
- The Makefile's CPU flags are Cortex-M7, Thumb, FPv5-D16 hard float (`-mfpu=fpv5-d16 -mfloat-abi=hard`), `-std=gnu11 -O2 -g3`.
- Linker script: `STM32H753ZITX_FLASH.ld`; float printf is not used in firmware.

## Verified scope and limitations

- Builds, firmware host tests, host-tool tests and the frozen GUI smoke test are verified without hardware.
- **No ST-LINK board, camera or real motor was connected during development**, so real DCMI capture, serial transport and physical motion still need validation on hardware.
- The GUI executable is unsigned; Windows SmartScreen may display an "Unknown publisher" warning.
- The Doxygen build and Pages deployment run in CI; confirm the workflow passes and the Pages source is set to GitHub Actions after pushing.
