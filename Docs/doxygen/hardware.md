# Hardware & pinout {#hardware}

The firmware targets the **NUCLEO-H753ZI** board (MB1137, STM32H753ZIT6, Cortex-M7). See the repository's [Docs/HARDWARE.md](https://github.com/KarimSabry-297/NucleoH753_BT656_AF/blob/main/Docs/HARDWARE.md) for the full wiring checklist and bring-up procedure.

## Board and clocks

| Item | Configuration |
|---|---|
| Board | NUCLEO-H753ZI (MB1137), STM32H753ZIT6, 2 MB Flash, 1 MB RAM |
| HSE | 8 MHz from the ST-LINK MCO on PH0/OSC_IN, configured as **HSE bypass** (`RCC_HSE_BYPASS`) |
| PLL1 | M=1, N=60, P=1, Q=2, R=2; VCO 480 MHz, input range 8–16 MHz |
| SYSCLK / HCLK | 480 MHz / 240 MHz |
| APB1–APB4 | 120 MHz (USART3 kernel clock = PCLK1) |
| Voltage scaling | VOS0, LDO supply, Flash latency 4, programming delay 2 |
| Caches | I-cache and D-cache enabled after MPU setup |

The NUCLEO-H753ZI does not populate an HSE crystal: PH0 is driven by the ST-LINK 8 MHz MCO, so the firmware must use HSE bypass. `mcal_clock_init()` checks PWR supply configuration and returns negative on failure.

## Video source requirements

- **Format:** PAL 625/50 interlaced, 8-bit 4:2:2, ITU-R BT.656 embedded sync, 3.3 V logic.
- **Active field:** 720×288 luma samples per field; raw capture is `Cb Y Cr Y` pairs (1440 bytes per line, 414,720 bytes per field).
- **Pixel clock:** valid pixel clock supplied by the source; the default DCMI configuration samples on the rising edge (@ref BT656_PCK_POLARITY_RISING = 1).
- **Decoder setup:** the firmware does **not** configure the camera/decoder over SCCB/I2C and does not generate XCLK. The source must boot already set to PAL BT.656 embedded-sync output.
- **Sync pins:** embedded-sync mode requires no HSYNC/VSYNC connections.

### DCMI + DMA pin map (AF13)

| Signal | Pin | Notes |
|---|---|---|
| DCMI_D0 | PC6 | AF13 |
| DCMI_D1 | PC7 | AF13 |
| DCMI_D2 | PC8 | AF13 |
| DCMI_D3 | PC9 | AF13 |
| DCMI_D4 | PC11 | AF13 |
| DCMI_D5 | PB6 | AF13 |
| DCMI_D6 | PB8 | AF13 |
| DCMI_D7 | PB9 | AF13 |
| DCMI_PIXCLK | PA6 | AF13 |
| HSYNC / VSYNC | — | not used (embedded sync) |

PB7 (blue LED LD2) is deliberately **not** used as DCMI_VSYNC; the DCMI pin setup configures only the data bus and PIXCLK. DMA2 Stream 3 is used with request `DMA_REQUEST_DCMI`.

### Embedded sync codes

| Code | Value | Unmask | Meaning |
|---|---|---|---|
| Frame Start (`FSC`) | `0xFF` | `0x00` | frame-start code disabled (all unused codes = frame end) |
| Frame End (`FEC`) | `0xFF` | `0x00` | frame-end code disabled |
| Line Start (`LSC`, SAV) | `0x80` | `0xB8` | compares bit 7 = 1, V = 0, H, P3; F bit ignored so both fields are accepted |
| Line End (`LEC`, EAV) | `0x9D` | `0xB8` | same mask; active-line EAV |

If the captured image is shifted or noisy, verify the code values, unmask masks and PIXCLK polarity against the transmitter datasheet. `BT656_PCK_POLARITY_RISING` can be set to 0 in `Core/Inc/app_config.h` if the decoder/cable inversions require sampling on the falling edge.

## ST-LINK Virtual COM Port

| Signal | Pin | Peripheral |
|---|---|---|
| VCP TX (ST-LINK → MCU RX) | PD9 | USART3_RX, AF7 |
| VCP RX (MCU TX → ST-LINK) | PD8 | USART3_TX, AF7 |
| Format | — | 921600 baud, 8 data bits, 1 stop bit, no parity, no flow control |

USART3 is clocked from PCLK1 (120 MHz). RX uses a 512-byte interrupt-driven ring buffer with overrun/error counters reported in `status`.

## User LEDs

| LED | Color | Pin | Firmware use |
|---|---|---|---|
| LD1 | Green | PB0 | Heartbeat, toggles every 500 ms |
| LD2 | Blue | PB7 | On while an autofocus sweep is active |
| LD3 | Red | PB14 | On for 1 s after the last recorded error |

All three LEDs are active high and configured as push-pull outputs by @ref bsp_led_init.

## Memory placement

| Memory | Base | Size | Placement |
|---|---|---|---|
| Flash | `0x08000000` | 2 MB | Vector table, code, read-only data |
| DTCMRAM | `0x20000000` | 128 KB | Stack (top), data, bss, metric self-test buffers |
| D2 SRAM | `0x10000000` | 288 KB | `.luma_buffer` — 207,360-byte luma plane |
| AXI SRAM | `0x24000000` | 512 KB | `.dma_buffer` — 414,720-byte raw field; non-cacheable MPU region |

The MPU marks the entire 512 KB AXI SRAM as Normal, non-cacheable, shareable. This allows the CPU to read DCMI DMA data without cache maintenance; D2 SRAM remains cacheable for the CPU-only luma plane.

## Motor backend

No physical motor is wired in the default build. @ref motor_sim_ops provides instant simulated moves between logical positions `min_pos` and `max_pos`. The board's timer/PWM/GPIO pins are free for a real backend implementing @ref motor_backend_ops_t; see @ref architecture.
