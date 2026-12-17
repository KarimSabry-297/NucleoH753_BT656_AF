# Hardware Guide

This document describes the assumed hardware, wiring, clocks, and memory
layout for the NUCLEO-H753ZI BT.656 autofocus firmware. Everything here is a
configuration point: if your camera/decoder or board revision differs, adjust
the corresponding constants in `Core/Inc/app_config.h` and the pin table in
`MCAL/Src/mcal_dcmi.c`.

## Board

- **NUCLEO-H753ZI** (MB1137), STM32H753ZIT6, LQFP144.
- 2 MB flash, 1 MB SRAM total, Cortex-M7 at up to 480 MHz.
- On-board ST-LINK/V2-1 with Virtual COM Port (VCP) and SWD.
- 8 MHz HSE clock from the ST-LINK MCO output on PH0/OSC_IN (HSE bypass; no
  HSE crystal is populated), 32.768 kHz LSE crystal.

The 8 MHz HSE is only present while the ST-LINK section is powered (normally
from the ST-LINK USB connector). If you power the target only from VIN/E5V
with the ST-LINK unpowered, the PLL cannot lock and the firmware stops in the
fatal loop in `main()`. The MCO path is enabled by solder bridges SB112/SB149
(ON by default on MB1137).
- Supply configuration: **LDO**, voltage scale **VOS0** (overdrive).

The project does not use the SMPS, external SDRAM, QSPI, Ethernet, USB, or SD
card.

## Video source

The firmware expects a source that already outputs **BT.656 / ITU-R BT.656**
with:

| Property | Value |
|----------|-------|
| Standard | PAL 625/50, interlaced |
| Active samples | 720 pixels/line |
| Active lines per field | 288 (one field) |
| Data width | 8-bit parallel |
| Chroma format | 4:2:2, byte order `Cb Y Cr Y` |
| Synchronization | Embedded SAV/EAV codes (no HSYNC/VSYNC) |
| Pixel clock | 27 MHz nominal (PAL) |
| Logic level | 3.3 V |

Typical sources are a PAL camera module with a BT.656 encoder, an analog
camera + video decoder (TVP5150, ADV7180, SAA7113, …), or an FPGA/HDMI-to-BT.656
converter.

**The firmware does not configure the source.** There is no SCCB/I2C camera
initialization and no XCLK output. The decoder must be programmed (by its
default strapping, a host MCU, or an external programmer) before the STM32
starts capturing. If your decoder needs an XCLK, generate it externally (often
27 MHz) or add an I2C/XCLK init step.

### Embedded sync codes

`app_config.h` uses the RM0433 §31.3.6 “ITU656 mode 1” setup:

| Constant | Value | Meaning |
|----------|-------|---------|
| `BT656_SYNC_FSC` | `0xFF` | frame start disabled |
| `BT656_SYNC_FEC` | `0xFF` | all unused codes treated as frame end |
| `BT656_SYNC_LSC` | `0x80` | SAV (active line) |
| `BT656_SYNC_LEC` | `0x9D` | EAV (active line) |
| `BT656_SYNC_LSC_UNMASK` | `0xB8` | compare bits 7,5,4,3 |
| `BT656_SYNC_LEC_UNMASK` | `0xB8` | compare bits 7,5,4,3 |
| `BT656_SYNC_FSC_UNMASK` | `0x00` | no frame-start comparison |
| `BT656_SYNC_FEC_UNMASK` | `0x00` | no frame-end comparison |

The `0xB8` unmask compares the fixed `1` bit, `V=0`, `H`, and the `P3`
protection bit, while ignoring the field bit `F` and the field-dependent
protection bits. This accepts both interlaced fields without reconfiguring the
DCMI between them. See RM0433 §31.3.6 and the DCMI_ESCR/DCMI_ESUR registers.

If the decoder emits different codes, or the image is shifted/garbled, dump a
frame and compare the actual SAV/EAV values with a logic analyzer before
changing the constants.

### Pixel clock polarity

`BT656_PCK_POLARITY_RISING` is `1` by default. BT.656 transmitters normally
launch data on the falling edge, so the receiver samples on the rising edge.
If the captured image is shifted by one pixel, shows alternating noise, or is
otherwise unstable, try `0` (`DCMI_PCKPOLARITY_FALLING`) in `app_config.h`.

## DCMI pin map

All signals are alternate function **AF13**, 3.3 V, with internal pull-ups
enabled. HSYNC/VSYNC are not used in embedded-sync mode.

| Signal | MCU pin | Direction | Board header / note |
|--------|---------|-----------|---------------------|
| D0 | PC6 | input | morpho header |
| D1 | PC7 | input | morpho header |
| D2 | PC8 | input | morpho header |
| D3 | PC9 | input | morpho header |
| D4 | PC11 | input | morpho header |
| D5 | PB6 | input | morpho header |
| D6 | PB8 | input | morpho header |
| D7 | PB9 | input | morpho header |
| PIXCLK | PA6 | input | morpho header |
| HSYNC | PA4 | — | not connected/used |
| VSYNC | PB7 | — | **not used**: PB7 drives the blue LED |

Confirm the header positions against the MB1137 schematic (UM1974) for your
board revision. Keep the camera wires short, provide a solid ground return
next to PIXCLK, and consider 22–33 Ω series resistors on PIXCLK and data if
the cable is longer than a few centimetres.

> Do not drive 5 V logic into the STM32 pins. Use a level shifter if the
> decoder output is 5 V.

## Console, LEDs, button

| Function | Pin | Notes |
|----------|-----|-------|
| VCP TX | PD8 | USART3 TX, AF7, to ST-LINK |
| VCP RX | PD9 | USART3 RX, AF7, from ST-LINK |
| VCP baud | — | 921600 8N1, no flow control (`VCP_UART_BAUD`) |
| Green LED | PB0 | heartbeat, toggles every 500 ms |
| Blue LED | PB7 | on while an autofocus sweep is active |
| Red LED | PB14 | on for 1 s after an application error |
| User button | PC13 | not used (active low) |

The VCP is the ST-LINK virtual COM port; no external USB-UART adapter is
needed. If 921600 is unreliable on your host/cable, lower `VCP_UART_BAUD`
(for example to 460800 or 115200) and rebuild.

## Clock tree

```
ST-LINK MCO 8 MHz ──► PH0/OSC_IN ──► PLL1 (M=1) ──► 8 MHz
                                      └─► VCO ×60 = 480 MHz
                                            ├─ P=1 ──► SYSCLK 480 MHz
                                            ├─ Q=2 ──► 240 MHz (unused)
                                            └─ R=2 ──► 240 MHz (unused)

SYSCLK 480 ──► HCLK /2 = 240 MHz
HCLK 240 ──► APB1/APB2/APB3/APB4 /2 = 120 MHz
```

- Voltage scale: **VOS0**, supply: **LDO**.
- Flash latency: **4 wait states**, programming delay `WRHIGHFREQ = 10`
  (`FLASH_PROGRAMMING_DELAY_2`, valid 225–240 MHz AXI at VOS0).
- I-cache and D-cache enabled after the MPU is configured.
- DWT cycle counter provides the microsecond timebase.
- USART3 kernel clock is explicitly selected as **PCLK1** (120 MHz), so the
  baud rate is independent of HSI/HSE changes.

If `mcal_clock_init()` fails, `main()` enters a fatal loop before the console
exists. The most common causes are a missing/failed 8 MHz ST-LINK MCO clock or
an unexpected supply configuration. Check `HAL_PWREx_GetSupplyConfig()` and
the board’s option bytes if you change the power design. If you build a custom
board with an HSE crystal instead, change `RCC_HSE_BYPASS` to `RCC_HSE_ON` in
`MCAL/Src/mcal_clock.c`.

## Memory map

| Region | Base | Size | Use |
|--------|------|------|-----|
| FLASH | `0x08000000` | 2 MB | vector table, code, rodata, .data load image |
| DTCM | `0x20000000` | 128 KB | .data, .bss, stack (8 KB), heap (512 B) |
| D2 SRAM | `0x10000000` | 288 KB | `.luma_buffer` (720×288 = 207,360 B) |
| AXI SRAM | `0x24000000` | 512 KB | `.dma_buffer` (414,720 B raw field) |

- **AXI SRAM is configured non-cacheable** by MPU region 0, because the DCMI
  DMA writes there and the CPU reads it directly. No cache maintenance is
  required.
- **D2 SRAM** is only accessed by the CPU. Its clocks (`D2SRAM1/2/3`) are
  enabled in `main.c`.
- DTCM is not cacheable and is the fastest RAM; it holds the stack and
  application state.
- The metric self-test uses two 192×192 static planes, which is why DTCM usage
  is higher than the application state alone (see the memory table in the
  README).

## Wiring checklist

- [ ] Camera/decoder powered from a stable 3.3 V supply, ground common with
      the Nucleo.
- [ ] PIXCLK → PA6, D0…D7 → PC6, PC7, PC8, PC9, PC11, PB6, PB8, PB9.
- [ ] Source configured for PAL, 8-bit 4:2:2, embedded sync (BT.656).
- [ ] Source pixel clock present (27 MHz for PAL); oscilloscope/logic
      analyzer check recommended.
- [ ] No 5 V signals on STM32 pins.
- [ ] ST-LINK USB connected; VCP visible in Device Manager.
- [ ] Serial terminal at 921600 8N1, no flow control.
- [ ] Blue LED (PB7) is not used as VSYNC.

## Bring-up procedure

1. **Power only the board** (no camera) and open the VCP. Reset. The banner and
   `SELFTEST ... pass` lines should appear. If not, check the baud rate and the
   ST-LINK driver.
2. Run `test`. All three self-tests should pass; this validates the metric and
   sweep code independently of the camera.
3. Connect the camera and check its output with a scope: PIXCLK 27 MHz,
   activity on D0…D7, SAV/EAV codes `FF 00 00 8x`/`FF 00 00 9x`.
4. Run `cap`. A successful capture prints a `FRAME,...` line with a non-zero
   sequence and a plausible score. A timeout (`rc=-3`) means no field was
   detected: check PIXCLK, decoder configuration, ground, and
   `BT656_PCK_POLARITY_RISING`.
5. Run `dump` to download a PGM. View it in GIMP/IrfanView or with
   `python Tools/af_plot.py` (the plot tool is for scores, not images; use any
   PGM viewer). A correct PAL field is 720×288, monochrome, upright.
   - Diagonal tearing → PIXCLK polarity or sync codes.
   - Wrong height/black bands → source is NTSC or full-frame progressive.
   - All zeros/255 → data pins swapped or decoder not transmitting.
6. Run `status` and confirm `cap_ok` increases, `timeouts=0`, `errors=0`.
7. Set the ROI and metric for your scene, e.g. `roi auto 30`, `metric
   tenengrad`, then `cap` a few times while moving focus by hand. The score
   should peak at best focus.
8. When the motor driver is ready, implement a `motor_ops_t` backend (see
   below), wire it in `app_init()`, and use `motor 500` / `af start`.

## Motor backend

`ECUAL/Inc/motor.h` defines:

```c
typedef struct
{
  int  (*init)(void *ctx, int32_t min, int32_t max);
  int  (*move_to)(void *ctx, int32_t position);
  int  (*position)(void *ctx);
  bool (*ready)(void *ctx);
  const char *name;
} motor_ops_t;
```

- `move_to()` must block until the move is complete. The sweep adds
  `settle_ms` after the call, so mechanical ringing can be absorbed there.
- Positions are signed 32-bit integers in whatever unit your mechanism uses.
  The default scan range is 0…1000.
- `ready()` should report whether the driver is initialised and has no fault.
- `name` appears in `STATUS motor=...` and is useful for diagnostics.
- Pass your ops table in `app_init()`:

```c
if (motor_init(&g_app.motor, &my_motor_ops, &my_motor_ctx,
               AF_DEFAULT_SCAN_MIN, AF_DEFAULT_SCAN_MAX) != 0)
{
  ...
}
```

Nothing in `focus_sweep.c` needs to change. A stepper backend typically needs
a timer for STEP pulses, a DIR pin, a home/limit input, and soft limits; a
servo/DAC backend can map position to a comparator or DAC value.

## Adapting to other video formats

- **NTSC 525/60:** set `BT656_FIELD_HEIGHT` to `240`. Raw bytes become
  345,600 and DMA words 86,400; the capture/luma/metric code scales
  automatically. Keep the same embedded sync settings.
- **Progressive frames:** BT.656 progressive uses a different V-bit pattern
  and full-frame line counts (576/480). Set the height accordingly and verify
  the SAV/EAV unmask accepts the frame; the current 288-line default is for
  one interlaced PAL field.
- **External sync (HSYNC/VSYNC):** not supported by this configuration. It
  would require `DCMI_SYNCHRO_HARDWARE`, VSYNC on PB7 (conflicts with the blue
  LED), and different capture lengths.
- **16-bit YUV/RGB:** not supported; embedded sync requires 8-bit data width.
