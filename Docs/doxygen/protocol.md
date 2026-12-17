# Serial protocol & host tools {#protocol}

The firmware exposes a line-oriented console on the ST-LINK Virtual COM Port (USART3: PD8/PD9, AF7). The complete byte-level reference, including every record field and CSV schema, lives in [Docs/PROTOCOL.md](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/PROTOCOL.md).

## Link settings

| Setting | Value |
|---|---|
| Port | ST-LINK VCP (COM port on the host) |
| Baud rate | 921600 |
| Framing | 8 data bits, 1 stop bit, no parity, no flow control |
| Line endings | CR, LF or CRLF accepted; responses end with CRLF |
| Input line buffer | 96 bytes (`CLI_LINE_MAX`), up to 8 tokens (`CLI_MAX_TOKENS`) |
| Line editing | Backspace (8) and delete (127) supported; lines over 95 characters report `ERR line too long` |
| Case | Commands and keywords are case-sensitive |

Pressing reset prints a banner with firmware version, clock tree, capture geometry and self-test results:

```text
NUCLEO-H753ZI BT.656 focus / autofocus firmware
VERSION fw=1.0.0 built=...
CLOCK sysclk=480000000 hclk=240000000 pclk1=120000000
CAPTURE PAL 625/50 field 720x288 raw=414720B
Type 'help' for commands. Default source is camera; use
'source sim' to exercise the full autofocus sweep without hardware.
SELFTEST luma=pass metric=pass sweep=pass
```

`help` is built into @ref cli.c and lists every registered command from the table in `APP/Src/app_cli.c`.

## Command summary

| Command | Usage | Description |
|---|---|---|
| `status` | `status` | Show firmware, clock, ROI, source, streaming, motor, sweep and UART statistics |
| `version` | `version` | Firmware version and compiler version |
| `cap` | `cap [1..20]` | Capture N fields (default 1) and print one `FRAME` line per field |
| `dump` | `dump` | Send the latest luma field as a binary PGM (P5) image |
| `test` | `test` | Run luma, metric and sweep self-tests; prints a `TEST` line |
| `metric` | `metric tenengrad\|laplacian` | Select the score used for autofocus (`ten`/`lap` accepted) |
| `lap` | `lap on\|off` | Enable or disable Laplacian variance computation |
| `roi` | `roi auto [pct]`, `roi full`, or `roi <x> <y> <w> <h>` | Set the region of interest |
| `scan` | `scan <min> <max>` | Set the motor scan range |
| `steps` | `steps <coarse> <fine>` | Set coarse and fine step sizes (`1 ≤ fine ≤ coarse`) |
| `settle` | `settle <ms>` | Delay after each move before measuring (0–60000 ms) |
| `avg` | `avg <1..32>` | Frames averaged per sweep point |
| `retries` | `retries <0..10>` | Measurement retries per point |
| `motor` | `motor <position>` | Move the focus motor to a logical position |
| `af` | `af start\|stop\|status` | Start, abort or inspect the autofocus sweep |
| `source` | `source camera\|sim` | Select real DCMI capture or the synthetic score source |
| `simfocus` | `simfocus <position>` | Synthetic in-focus position (default 500) |
| `simnoise` | `simnoise <0..100>` | Synthetic noise amplitude in percent |
| `stream` | `stream on\|off` | Enable/disable periodic `FRAME` telemetry (default off) |
| `period` | `period <ms>` | Streaming period, 20–60000 ms (default 200 ms) |
| `led` | `led green\|blue\|red\|all on\|off\|toggle` | Control the user LEDs |
| `reset` | `reset` | Restore default settings |

Responses follow a simple pattern: successful configuration commands print `OK <what>`, usage errors print `USAGE ...`, and failures start with `ERR ...`. Settings commands are rejected while the sweep is active. `af start` turns periodic streaming off; `dump` requires camera source, no active sweep and streaming off.

## Telemetry records

### `FRAME`

Emitted by `cap`, periodic streaming and the GUI capture tab. Comma-separated fields:

```text
FRAME,seq,time_ms,source,motor_pos,metric,score,tenengrad,sobel_rms,laplacian_variance,mean_luma,std_luma,grad_pixels,roi_x,roi_y,roi_w,roi_h,capture_us,metric_us
```

Scores use 3 decimals; luma mean/std use 2 decimals. `source` is `camera` or `sim`. The exact column mapping is documented in @ref telemetry and [Docs/PROTOCOL.md](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/PROTOCOL.md).

### `STATUS`

Five `STATUS` lines report clocks, configuration, motor/sweep configuration, sweep runtime and frame/UART counters:

```text
STATUS fw=... board=NUCLEO-H753ZI sysclk=... hclk=... pclk1=...
STATUS metric=tenengrad lap=on roi=180,72,360,144 source=camera stream=off period=200ms
STATUS motor=sim pos=0 range=0..1000 coarse=100 fine=20 settle=40ms avg=3
STATUS sweep=idle phase=coarse point=1/11 af_runs=0
STATUS frames=0 cap_ok=0 timeouts=0 errors=0 last_err=0 uart_ovr=0 uart_err=0 uptime=...
```

### Autofocus records

```text
AF,START,<scan_min>,<scan_max>,<coarse_step>,<fine_step>,<settle_ms>,<avg_frames>,<metric>
AF,PT,<coarse|fine>,<index>/<total>,<position>,<score>
AF,DONE,<best_pos>,<best_score>,<coarse_best_pos>,<coarse_best_score>,<coarse_points>,<fine_points>,<elapsed_ms>
AF,ERR,<code>
AF,STOP,<state>,<phase>
```

`AF,PT` lines are emitted for every averaged point as the sweep progresses (see @ref focus_sweep_events_t). `AF,DONE` reports the final result after the motor has returned to the best fine position. `AF,ERR` carries @ref FOCUS_SWEEP_ERR_CONFIG (-1), @ref FOCUS_SWEEP_ERR_MOVE (-2) or @ref FOCUS_SWEEP_ERR_MEASURE (-3). `af status` prints a snapshot including the current state and phase.

### Error records

Capture errors appear as `ERR capture failed rc=<code>` with the @ref focus_capture_field error codes (`-1` not initialised, `-2` arm failed, `-3` timeout, `-4` DCMI error, `-5` disarm failed). `dump` and telemetry errors also start with `ERR`. See [Docs/PROTOCOL.md](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/PROTOCOL.md) for the full error table.

## Binary PGM dump

`dump` sends a binary P5 PGM directly after the command, with no text marker or length prefix:

```text
P5\n720 288\n255\n<207,360 raw luma bytes>
```

The header format is produced by @ref bt656_format_pgm_header and the luma plane by @ref focus_capture_luma. At 921600 baud the ~207 KB dump blocks the console for about 2.3 seconds, so do not send commands while a dump is in progress. The host tools frame the dump by reading the PGM header and exactly `width × height` bytes.

## Host tools and GUI

Host tools live in `Tools/` and share protocol, parsing and formatting code with the GUI:

| Tool | Purpose |
|---|---|
| `Tools/af_gui.py` | Tkinter Autofocus Console with Capture, Autofocus Sweep, Dump / Preview, Monitor, Plot and Console tabs; standalone release `NucleoH753_AF_GUI.exe` v1.0.0 |
| `Tools/af_capture.py` | CLI: `--list`, `info`, `selftest`, `capture`, `sweep`, `dump`, `monitor`, `command` |
| `Tools/af_plot.py` | Plot sweep CSV or FRAME CSV; optional PNG export via matplotlib |

Example CLI session:

```bash
python Tools/af_capture.py --list
python Tools/af_capture.py info --port COM5
python Tools/af_capture.py capture --port COM5 --count 10 --out frames.csv
python Tools/af_capture.py sweep --port COM5 --sim --out af_points.csv
python Tools/af_plot.py af_points.csv --png af_curve.png
```

The GUI and CLI share the same protocol layer (`Tools/af_capture.py`) and CSV/plot helpers (`Tools/af_plot.py`). Tests use an in-memory fake firmware link so capture, sweep, stop, dump/preview, monitor, plot and console flows run without hardware; see @ref build_test.
