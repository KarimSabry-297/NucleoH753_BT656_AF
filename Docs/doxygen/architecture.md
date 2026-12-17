# Architecture & data flow {#architecture}

This page describes how a field travels from the BT.656 input to a focus score and how the autofocus sweep uses those scores. The implementation is split into five layers; each layer only calls downward.

## Layered architecture

| Layer | Directory | Key modules | Depends on |
|---|---|---|---|
| **APP** | `APP/` | @ref app_core, @ref app_internal | Services, ECUAL, MCAL |
| **Services** | `Services/` | @ref bt656_luma, @ref focus_metric, @ref focus_capture, @ref focus_sweep, @ref cli, @ref telemetry | MCAL for UART/time only; metric and sweep logic are pure C |
| **ECUAL** | `ECUAL/` | @ref bsp_led, @ref motor | MCAL GPIO; motor contract is pure C |
| **MCAL** | `MCAL/` | @ref mcal_clock, @ref mcal_mpu, @ref mcal_gpio, @ref mcal_time, @ref mcal_uart, @ref mcal_dcmi | STM32H7 HAL + CMSIS |
| **Core** | `Core/` | `main.c`, `stm32h7xx_it.c`, `syscalls.c`, `app_config.h`, `stm32h7xx_hal_conf.h` | Startup, linker script, HAL configuration |

```mermaid
flowchart TB
    subgraph APP["APP — application"]
        MAIN["main / app_init / app_run"] --> CLI["app_cli.c command handlers"]
        MAIN --> GLUE["measurement & telemetry glue"]
    end
    subgraph SERV["Services — reusable middleware"]
        SWEEP["focus_sweep FSM"]
        METRIC["focus_metric ROI + scores"]
        CAP["focus_capture orchestration"]
        LUMA["bt656_luma extraction + PGM"]
        TEL["telemetry formatting"]
        PARSER["cli parser"]
    end
    subgraph ECU["ECUAL"]
        LED["bsp_led"]
        MOT["motor vtable + sim"]
    end
    subgraph MCAL["MCAL — STM32H753 drivers"]
        DCMI["mcal_dcmi + DMA2 Stream3"]
        UART["mcal_uart VCP"]
        GPIO["mcal_gpio"]
        CLK["mcal_clock"]
        MPU["mcal_mpu + caches"]
        TIME["mcal_time SysTick + DWT"]
    end
    subgraph CORE["Core"]
        START["startup, vectors, newlib stubs"]
        CFG["app_config.h"]
    end

    MAIN --> GLUE
    GLUE --> SWEEP
    GLUE --> METRIC
    GLUE --> TEL
    CLI --> PARSER
    CLI --> SWEEP
    CLI --> MOT
    SWEEP --> MOT
    SWEEP --> GLUE
    CAP --> DCMI
    CAP --> LUMA
    CAP --> TIME
    GLUE --> CAP
    GLUE --> METRIC
    GLUE --> MOT
    TEL --> UART
    PARSER --> UART
    DCMI --> GPIO
    UART --> GPIO
    LED --> GPIO
    MOT --> TIME
    START --> MPU
    START --> CLK
    START --> TIME
    START --> MAIN
```

## Reset and initialisation order

The STM32H7 requires a careful bring-up order, implemented in `Core/Src/main.c`:

1. **`mcal_mpu_init()`** — configure region 0 so the entire AXI SRAM (`0x24000000`–`0x2407FFFF`, 512 KB) is Normal, non-cacheable, shareable. This must happen before the D-cache is enabled so DMA writes are immediately visible to the CPU.
2. **`HAL_Init()`** — initialise the HAL and SysTick using the 64 MHz HSI reset clock.
3. **`mcal_clock_init()`** — configure the 8 MHz HSE bypass from the ST-LINK MCO on PH0, PLL1 to 480 MHz SYSCLK, VOS0 with LDO supply, Flash latency 4, HCLK 240 MHz and APB1–4 120 MHz.
4. **`mcal_time_init()`** — enable the DWT cycle counter for microsecond capture timings.
5. **D2 SRAM clocks + `mcal_cache_enable()`** — enable the D2 SRAM clock gates (the luma buffer lives there) and then turn on the I-cache and D-cache.
6. **`app_init()`** — LEDs, VCP UART at 921600 baud, simulated motor, DCMI + DMA2 capture, autofocus sweep configuration and the built-in self-tests.
7. **`app_run()`** — enter the superloop forever.

If the clock tree fails, `fatal_loop()` spins before the console exists; a UART init failure lights the red LED and halts.

## Memory map

Linker regions are defined in `STM32H753ZITX_FLASH.ld`:

| Region | Address | Size | Section / use |
|---|---|---|---|
| **FLASH** | `0x08000000` | 2048 KB | Vector table, code, read-only data |
| **DTCMRAM** | `0x20000000` | 128 KB | Stack (top of DTCM), `.data`, `.bss`, metric self-test buffers |
| **D2SRAM** | `0x10000000` | 288 KB | `.luma_buffer` — extracted 720×288 luma plane (207,360 B) |
| **AXISRAM** | `0x24000000` | 512 KB | `.dma_buffer` — raw BT.656 field written by DMA2 Stream 3 (414,720 B) |

The raw DMA buffer is allocated in `.dma_buffer` (`Services/Src/focus_capture.c`) and marked non-cacheable by the MPU. The luma buffer is allocated in `.luma_buffer` and only touched by the CPU, so it can remain cacheable. Both buffers are 32-byte aligned.

## Capture pipeline

```mermaid
sequenceDiagram
    participant APP as app / focus_sweep
    participant CAP as focus_capture
    participant DCMI as mcal_dcmi
    participant DMA as DMA2 Stream3
    participant MEM as AXI SRAM
    participant CPU as Cortex-M7

    APP->>CAP: focus_capture_measure(roi, lap, out)
    CAP->>CAP: t0 = mcal_time_now_us()
    CAP->>DCMI: mcal_dcmi_arm()
    DCMI->>DMA: HAL_DCMI_Start_DMA(SNAPSHOT, 103680 words)
    Note over DCMI,DMA: waits for embedded-sync SAV/EAV codes
    DMA-->>MEM: writes Cb Y Cr Y ... packed into 32-bit words
    DMA-->>APP: frame callback -> s_frame_flag
    CAP->>CAP: wait CAPTURE_DMA_DRAIN_MS + __DMB()
    CAP->>DCMI: mcal_dcmi_disarm()
    CAP->>CPU: bt656_extract_luma_field(raw -> luma)
    CAP->>CPU: focus_metric_compute(luma, roi, ...)
    CAP->>CAP: t2 = mcal_time_now_us()
    CAP-->>APP: result + capture_us + metric_us
```

### DCMI configuration

`focus_capture_init()` fills @ref mcal_dcmi_config_t from the macros in `Core/Inc/app_config.h`:

| Parameter | Value | Meaning |
|---|---|---|
| Synchronisation | embedded sync, mode 1 | ITU-R BT.656 compatible, no HSYNC/VSYNC pins |
| Frame start `FSC` / unmask | `0xFF` / `0x00` | frame-start code disabled; unused codes treated as frame end |
| Frame end `FEC` / unmask | `0xFF` / `0x00` | frame-end code disabled |
| Line start `LSC` / unmask | `0x80` / `0xB8` | SAV active line; F bit ignored so either field passes |
| Line end `LEC` / unmask | `0x9D` / `0xB8` | EAV active line; F bit ignored |
| Capture rate / data | all frames, 8-bit | `DCMI_CR_ALL_FRAME`, `DCMI_EXTEND_DATA_8B` |
| DMA | DMA2 Stream3, request DCMI | 32-bit peripheral/memory, FIFO full, high priority, normal mode |
| Transfer length | 103,680 words = 414,720 bytes | one PAL 720×288 field of 4:2:2 pairs |
| Pixel clock | rising edge by default | configurable via @ref BT656_PCK_POLARITY_RISING |

Because the DMA length exceeds `0xFFFF`, the ST HAL starts DMA in double-buffer mode automatically; the DCMI frame interrupt signals the end of the snapshot.

### Error handling and timing

`focus_capture_field()` returns:

| Return | Meaning | Statistics updated |
|---:|---|---|
| `0` | Success | `frames_ok` incremented, `last_error = 0` |
| `-1` | Not initialised or `out == NULL` | none |
| `-2` | DCMI arm failed | `errors++` |
| `-3` | No frame-start within 500 ms | `timeouts++` |
| `-4` | DCMI error callback fired | `errors++` |
| `-5` | Disarm failed | `errors++` |

`__DMB()` after the drain delay guarantees the CPU reads the completed DMA buffer. Capture and metric durations are measured with the DWT microsecond timer and reported in every `FRAME` line.

## Focus metrics

The region of interest is described by @ref focus_roi_t and clipped to the image before processing. By default the ROI is centred and covers 50% of both axes: on a 720×288 field that is `x=180, y=72, w=360, h=144`. Luma statistics use the full clipped ROI; gradient and Laplacian metrics use the ROI interior (one-pixel border excluded), so the default gradient area is 358×142 = 50,836 pixels.

For each interior pixel, with the 3×3 neighbourhood `p00 … p22`:

```text
gx = (p02 + 2·p12 + p22) − (p00 + 2·p10 + p20)      Sobel X
gy = (p20 + 2·p21 + p22) − (p00 + 2·p01 + p02)      Sobel Y
L  = 4·p11 − p01 − p21 − p10 − p12                   4-neighbour Laplacian
```

| Metric | Formula | Field in @ref focus_metric_result_t |
|---|---|---|
| **Tenengrad / Sobel** (default) | `tenengrad = mean(gx² + gy²)` | `tenengrad` |
| Sobel RMS | `sobel_rms = sqrt(tenengrad / 2)` | `sobel_rms` |
| **Laplacian variance** (optional) | `Var(L) = mean(L²) − mean(L)²` | `laplacian_variance` |
| ROI luma mean | `mean(Y)` over full clipped ROI | `mean_luma` |
| ROI luma standard deviation | `sqrt(mean(Y²) − mean(Y)²)` | `std_luma` |

All accumulators (`tenengrad_sum`, `laplacian_sum`, `laplacian_sq_sum`, `luma_sum`, `luma_sq_sum`) are 64-bit; division and `sqrt` happen once per frame. @ref focus_metric_score selects `laplacian_variance` when the configured metric is @ref FOCUS_METRIC_LAPLACIAN and `tenengrad` otherwise. Negative variances from floating-point rounding are clamped to zero.

## Autofocus sweep state machine

The sweep engine in @ref focus_sweep.c is independent of the hardware. The application injects three callbacks (@ref focus_sweep_io_t): `move_to(position)`, `measure(&score)` and `now_ms()`. Progress is reported through optional event callbacks: `on_point`, `on_done` and `on_error`.

```mermaid
stateDiagram-v2
    [*] --> MOVE
    MOVE --> SETTLE: move_to ok
    MOVE --> ERROR: move failed
    SETTLE --> MEASURE: settle_ms elapsed
    MEASURE --> MEASURE: frame received, avg not reached
    MEASURE --> MOVE: point averaged, more points in phase
    MEASURE --> MOVE: phase complete, start fine pass
    MEASURE --> RETURN_MOVE: fine phase complete
    MEASURE --> ERROR: retries exhausted
    RETURN_MOVE --> RETURN_SETTLE: move_to(best) ok
    RETURN_MOVE --> ERROR: move failed
    RETURN_SETTLE --> DONE: settle_ms elapsed
    DONE --> [*]
    ERROR --> [*]
```

### Coarse pass

Positions are `scan_min + k · coarse_step` for `k = 0 … N−1`, where `N = floor((scan_max − scan_min) / coarse_step) + 1`. The default 0…1000 range with step 100 yields 11 points. At each point the motor moves, waits `settle_ms` (40 ms default), then takes `avg_frames` measurements (3 default) and averages them. The best coarse position is the position with the highest average score.

### Fine pass

The fine range is centred on the best coarse position:

```text
fine_lo = max(scan_min, coarse_best − coarse_step)
fine_hi = min(scan_max, coarse_best + coarse_step)
```

The engine visits `fine_lo + k · fine_step` for `k = 0 … M−1`. With defaults and a coarse best at 500, the fine range is 400…600 step 20, giving 11 points. The best fine position becomes the sweep result.

### Return and completion

After the fine pass, the engine performs a final blocking move to the best fine position, waits `settle_ms`, then emits @ref focus_sweep_summary_t through `on_done()` and enters @ref FOCUS_SWEEP_DONE. The summary contains best/coarse positions and scores, point counts and total elapsed milliseconds.

### Constraints and failures

- At most @ref FOCUS_SWEEP_MAX_POINTS (64) positions are allowed in either phase. `focus_sweep_init()` rejects configurations whose coarse count or worst-case fine count (`2·coarse_step / fine_step + 1`) exceeds this, as well as zero/negative steps, `avg_frames == 0`, `min_pos > max_pos` or NULL callbacks. Rejected configurations return @ref FOCUS_SWEEP_ERR_CONFIG.
- A failed `measure()` callback is retried up to `max_retries` times at the same position; if retries are exhausted the sweep fails with @ref FOCUS_SWEEP_ERR_MEASURE. A failed move reports @ref FOCUS_SWEEP_ERR_MOVE.
- On any failure `on_error(code)` fires, `last_error` is set, `active` becomes false and the motor stays where it is. `on_done()` is not called.
- `focus_sweep_abort()` (used by `af stop`) cancels the active sweep without moving the motor and returns the FSM to @ref FOCUS_SWEEP_IDLE.
- A `NaN` score from `measure()` is treated as zero before averaging.
- No dynamic allocation is used; the caller owns the @ref focus_sweep_t instance.

## Motor abstraction

The sweep talks only to @ref focus_sweep_io_t. The application binds those callbacks to @ref motor_t in `APP/Src/app.c` (`app_sweep_move`, `app_sweep_measure`, `app_sweep_now`). To add a real motor, implement @ref motor_backend_ops_t and pass it to @ref motor_init instead of `motor_sim_ops`:

```c
static const motor_backend_ops_t my_motor_ops = {
    .name         = "stepdir",
    .init         = my_init,         /* optional, called once with range */
    .move_to      = my_move_to,      /* blocking absolute move      */
    .get_position = my_get_position, /* optional read-back          */
    .deinit       = NULL
};

motor_init(&g_app.motor, &my_motor_ops, &my_ctx,
           AF_DEFAULT_SCAN_MIN, AF_DEFAULT_SCAN_MAX);
```

Nothing in @ref focus_sweep.c or the APP sweep glue needs to change. `motor_move_to()` clamps targets to `[min_pos, max_pos]` and treats a non-zero backend return as an error (`-2`).

## Cooperative superloop

`app_run()` never blocks for more than one move or one capture. Each pass:

1. Calls `cli_poll()` to consume buffered UART bytes and dispatch a completed command line.
2. If a sweep is active, calls `focus_sweep_step()` once (at most one move or one frame/capture).
3. If periodic streaming is enabled (`stream on`) and the deadline has passed, captures one field, emits a `FRAME` line and schedules the next capture `stream_period_ms` later.
4. Updates the LEDs: green heartbeat toggles every 500 ms, blue is on during an active sweep, red is on for 1 s after the last recorded error.
5. Executes `__WFI()` until the next interrupt (SysTick, UART RX, DCMI/DMA).

Starting a sweep or a manual capture turns periodic streaming off, and `dump` refuses to run while streaming is on, so captures never overlap. Settings commands are rejected while a sweep is running (`ERR autofocus running, send 'af stop' first`).

## Built-in self-tests

Three hardware-independent self-tests run at boot and from the `test` command:

| Function | Coverage |
|---|---|
| @ref bt656_luma_selftest | 16×4 synthetic field layout (`Cb Y Cr Y`) and luma extraction round-trip |
| @ref focus_metric_selftest | Flat image, analytic step edge, sharp vs blurred checkerboard, ROI clipping, 64-bit accumulation |
| @ref focus_sweep_selftest | Full synthetic sweep with a fake motor and peak at 437; expects best position 440, 11 fine points and score 997.0 |

Boot output includes `SELFTEST luma=pass metric=pass sweep=pass`; the `test` command prints the same result.

## Extending the firmware safely

- **Different video format** — update @ref BT656_FIELD_WIDTH, @ref BT656_FIELD_HEIGHT and the sync-code macros in `Core/Inc/app_config.h`; check the DMA length and buffer placement in `STM32H753ZITX_FLASH.ld`. NTSC or progressive sources need a different field geometry and possibly sync masks.
- **Different pinout** — change the DCMI/UART/LED pin setup in `MCAL/Src/mcal_dcmi.c`, `MCAL/Src/mcal_uart.c` and `Core/Inc/app_config.h`.
- **New metric** — add a field to @ref focus_metric_result_t, compute it in `focus_metric_compute()`, add a value to @ref focus_metric_kind_t and teach @ref focus_metric_score and @ref focus_metric_kind_name about it; add a self-test case.
- **Real motor** — implement @ref motor_backend_ops_t and swap `motor_sim_ops` in `app_init()`.
