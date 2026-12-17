# Serial Protocol

The firmware exposes a line-oriented console on the ST-LINK Virtual COM Port.

```
921600 baud, 8 data bits, no parity, 1 stop bit, no flow control
```

- Input lines end with `\r`, `\n`, or `\r\n`; output lines end with `\r\n`.
- There is no prompt and no local echo.
- Commands are **case-sensitive**.
- Each input line is limited to 95 characters and 8 tokens; longer lines are
  rejected with `ERR line too long`.
- Backspace (`0x08`) and delete (`0x7F`) edit the current line.
- All values are decimal integers unless noted. Scores are printed with three
  decimals; luma mean/std with two.

The host tools `Tools/af_capture.py` and the tkinter GUI `Tools/af_gui.py`
implement this protocol, including the binary PGM dump.

## Command summary

| Command | Usage | Reply |
|---------|-------|-------|
| `status` | `status` | 5 `STATUS` lines, plus `LAST` if a camera frame was measured |
| `version` | `version` | one `VERSION` line |
| `cap` | `cap [1..20]` | one `FRAME` line per field |
| `dump` | `dump` | binary PGM, then `DUMP,DONE` |
| `test` | `test` | one `TEST` line |
| `metric` | `metric tenengrad\|laplacian` | `OK metric=...` |
| `lap` | `lap on\|off` | `OK lap=on/off` |
| `roi` | `roi auto [1..100]`, `roi full`, or `roi <x> <y> <w> <h>` | `ROI x,y,w,h` |
| `scan` | `scan <min> <max>` | `SCAN min..max` |
| `steps` | `steps <coarse> <fine>` | `OK steps` |
| `settle` | `settle <0..60000>` | `OK settle` |
| `avg` | `avg <1..32>` | `OK avg` |
| `retries` | `retries <0..10>` | `OK retries` |
| `motor` | `motor <position>` | `MOTOR pos=<n>` |
| `af` | `af start\|stop\|status` | `AF,START...`, `AF,STOP...`, `AF,STATUS...` |
| `source` | `source camera\|sim` | `OK source` (+ optional `WARN`) |
| `simfocus` | `simfocus <position>` | `OK simfocus=<n>` |
| `simnoise` | `simnoise <0..100>` | `OK simnoise=<n>%` |
| `stream` | `stream on\|off` | `OK stream=on/off` |
| `period` | `period <20..60000>` | `OK period=<n>ms` |
| `led` | `led green\|blue\|red\|all on\|off\|toggle` | `OK led` |
| `reset` | `reset` | `OK reset defaults` |
| `help` | `help` | usage text (one line per command) |

`help` is handled by the parser, not the application command table.

## Telemetry records

### `FRAME`

Emitted by `cap` and by periodic streaming (`stream on`).

```
FRAME,<seq>,<time_ms>,<source>,<motor_pos>,<metric>,<score>,<tenengrad>,<sobel_rms>,<laplacian_variance>,<mean_luma>,<std_luma>,<grad_pixels>,<roi_x>,<roi_y>,<roi_w>,<roi_h>,<capture_us>,<metric_us>
```

| # | Field | Type | Meaning |
|---|-------|------|---------|
| 1 | `FRAME` | tag | record type |
| 2 | `seq` | u32 | successful capture counter (resets on boot) |
| 3 | `time_ms` | u32 | `mcal_time_now_ms()` at print time |
| 4 | `source` | string | `camera` or `sim` |
| 5 | `motor_pos` | i32 | current motor position |
| 6 | `metric` | string | `tenengrad` or `laplacian` (selected score) |
| 7 | `score` | fixed 3 | selected metric used by the sweep |
| 8 | `tenengrad` | fixed 3 | mean `Gx²+Gy²` over ROI interior |
| 9 | `sobel_rms` | fixed 3 | `sqrt(tenengrad/2)` |
| 10 | `laplacian_variance` | fixed 3 | 0 when `lap off` |
| 11 | `mean_luma` | fixed 2 | ROI mean |
| 12 | `std_luma` | fixed 2 | ROI luma standard deviation |
| 13 | `grad_pixels` | u32 | ROI interior pixels used by gradients |
| 14–17 | `roi_x,y,w,h` | u32 | active ROI in pixels |
| 18 | `capture_us` | u32 | arm → luma ready (DWT microseconds) |
| 19 | `metric_us` | u32 | metric computation time |

Example:

```
FRAME,7,12345,camera,500,tenengrad,98765.432,98765.432,222.190,4123.456,128.00,80.12,51400,180,72,360,144,2100,3400
```

All fields are comma-separated with no embedded commas or spaces, so the line
can be consumed as CSV after dropping the leading tag.

### `VERSION`

```
VERSION fw=<string> built=<date> <time> gcc=<compiler version>
```

### `TEST`

```
TEST luma=pass metric=pass sweep=FAIL
```

The command returns a non-zero result internally on failure (visible to the
host tool, not in the UART protocol).

### `LAST`

Printed by `status` after the five `STATUS` lines when a real camera frame has
been measured:

```
LAST seq=<n> ten=<score> lap=<score> mean=<luma> std=<luma>
```

## `STATUS` records

`status` always prints these five lines:

```
STATUS fw=<ver> board=<name> sysclk=<Hz> hclk=<Hz> pclk1=<Hz>
STATUS metric=<name> lap=<on|off> roi=<x>,<y>,<w>,<h> source=<camera|sim> stream=<on|off> period=<ms>ms
STATUS motor=<backend> pos=<n> range=<min>..<max> coarse=<n> fine=<n> settle=<ms>ms avg=<n>
STATUS sweep=<state> phase=<phase> point=<i>/<n> af_runs=<n>[ last_af=<pos>/<score>]
STATUS frames=<n> cap_ok=<n> timeouts=<n> errors=<n> last_err=<n> uart_ovr=<n> uart_err=<n> uptime=<ms>ms
```

- `state`: `idle`, `move`, `settle`, `measure`, `return-move`,
  `return-settle`, `done`, or `error`.
- `phase`: `coarse`, `fine`, or `return`.
- `point` is 1-based; `1/0` is shown when no sweep points are configured.
- `last_err` is the last application-level capture/sweep code (0 if none).
- `uart_ovr` / `uart_err` count USART3 receive-ring overruns and hardware
  errors since boot.

## Autofocus records

### `AF,START`

Sent when `af start` is accepted. Periodic streaming is disabled first.

```
AF,START,<scan_min>,<scan_max>,<coarse_step>,<fine_step>,<settle_ms>,<avg_frames>,<metric>
```

Example:

```
AF,START,0,1000,100,20,40,3,tenengrad
```

### `AF,PT`

One line per measured point:

```
AF,PT,<phase>,<index>/<total>,<position>,<score>
```

- `phase` is `coarse` or `fine`.
- `index` is 1-based within the phase.
- `score` is the average of `avg_frames` measurements.

Example:

```
AF,PT,coarse,5/11,400,95000.000
AF,PT,fine,6/11,500,100000.000
```

### `AF,DONE`

End of a successful sweep; the motor has been moved to `best_position`.

```
AF,DONE,<best_pos>,<best_score>,<coarse_best_pos>,<coarse_best_score>,<coarse_points>,<fine_points>,<elapsed_ms>
```

Example:

```
AF,DONE,500,100000.000,500,99000.000,11,11,3456
```

`best_pos`/`best_score` are the best fine point (or the best coarse point if
the fine phase was skipped). `elapsed_ms` includes the final settle.

### `AF,ERR`

```
AF,ERR,<code>
```

| Code | Meaning |
|------|---------|
| `-1` | sweep configuration rejected at start |
| `-2` | motor move failed |
| `-3` | capture/measure failed after all retries |

The motor is not moved after an error. `status` shows the same code in
`last_err`.

### `AF,STOP`

```
AF,STOP,was_active=<0|1>,pos=<current_position>
```

Stopping an idle sweep is harmless.

### `AF,STATUS`

```
AF,STATUS,<state>,<phase>,<index>/<total>,pos=<n>[,best=<pos>/<score>]
```

`best` is present only after a completed sweep.

## Binary PGM dump

`dump` requires:

1. `source camera` (not `sim`),
2. a successfully initialised DCMI,
3. `stream off`,
4. no active autofocus sweep.

The reply is **not** a text line first. The firmware writes:

```
P5\n
<width> <height>\n
255\n
<width*height raw luma bytes>
DUMP,DONE\r\n
```

With the default build: `P5\n720 288\n255\n`, then 207,360 bytes, then
`DUMP,DONE\r\n`. The raw block is row-major, 8-bit grayscale, no padding.

Important details:

- The PGM header uses `\n`, not `\r\n`.
- Error replies (for example `ERR DCMI not initialised`) are ordinary text
  lines and appear instead of the header.
- At 921600 baud the transfer takes about 2.3 s (207 KB payload plus header).
  Do not send commands while it runs; the UART receive ring (512 bytes) can
  overflow.
- `Tools/af_capture.py dump` handles the text/PGM transition, parses the header,
  reads exactly `width*height` bytes, and expects `DUMP,DONE`.

Example host code (pyserial):

```python
ser.write(b"dump\r\n")
while True:
    line = ser.readline()
    if line.startswith(b"ERR"):
        raise RuntimeError(line)
    if line.strip() == b"P5":
        break
dims = ser.readline().split()
w, h = int(dims[0]), int(dims[1])
assert ser.readline().strip() == b"255"
pixels = ser.read(w * h)
assert ser.readline().startswith(b"DUMP,DONE")
open("frame.pgm", "wb").write(b"P5\n%d %d\n255\n" % (w, h) + pixels)
```

## Error records

All errors are single text lines beginning with `ERR` (warnings begin with
`WARN`). Common cases:

| Message | Cause |
|---------|-------|
| `ERR unknown command 'x', type help` | unknown command |
| `ERR line too long` | more than 95 characters |
| `ERR autofocus running, send 'af stop' first` | setting changed during a sweep |
| `ERR autofocus already running` | second `af start` |
| `ERR motor not ready` | motor backend not initialised |
| `ERR invalid settings (range/step/ROI), see help` | rejected configuration |
| `ERR capture failed rc=<n>` | camera capture failure (see below) |
| `ERR DCMI not initialised` | `dump` before DCMI init succeeded |
| `ERR dump needs a real capture, use 'source camera'` | `dump` while in sim mode |
| `ERR turn streaming off before 'dump'` | streaming is on |
| `ERR ROI out of range` | ROI outside 720×288 |
| `ERR motor rc=<n>` | motor backend move failure |
| `ERR af start rc=<n>` | sweep refused at start |

Capture return codes (`focus_capture_measure()`):

| Code | Meaning |
|------|---------|
| `-1` | capture service not initialised, or null output pointer |
| `-2` | DCMI/DMA arm failed (HAL state or DMA busy) |
| `-3` | no field detected within 500 ms (PIXCLK/sync missing) |
| `-4` | DCMI error interrupt (overrun/sync error); inner HAL code is kept in the capture stats |
| `-5` | DCMI disarm/stop failed |

`-3` is by far the most common during bring-up; see `Docs/HARDWARE.md`.

## Host tool CSV mapping

`Tools/af_capture.py capture` writes `frames.csv` with these columns, in the
same order as the `FRAME` record fields 2–19:

```
seq,time_ms,source,motor_pos,metric,score,tenengrad,sobel_rms,laplacian_variance,mean_luma,std_luma,grad_pixels,roi_x,roi_y,roi_w,roi_h,capture_us,metric_us
```

`Tools/af_capture.py sweep` writes `af_points.csv`:

```
phase,index,total,position,score
```

and a JSON summary next to it (`af_points.json` by default):

```json
{
  "start": { "scan_min": 0, "scan_max": 1000, "coarse_step": 100,
             "fine_step": 20, "settle_ms": 40, "avg_frames": 3,
             "metric": "tenengrad" },
  "summary": { "best_position": 500, "best_score": 100000.0,
               "coarse_best_position": 500, "coarse_best_score": 99000.0,
               "coarse_points": 11, "fine_points": 11, "elapsed_ms": 3456 },
  "points": [ { "phase": "coarse", "index": 1, "total": 11,
                "position": 0, "score": 10000.0 }, ... ]
}
```

`Tools/af_plot.py` reads either CSV and prints/saves a score-vs-position (or
score-vs-sequence) chart. The GUI uses the same CSV/JSON formats: its Capture,
Sweep, and Monitor tabs write them, and its Plot tab reads them.
