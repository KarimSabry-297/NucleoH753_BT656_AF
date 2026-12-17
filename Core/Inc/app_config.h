/**
 * @file    app_config.h
 * @brief   Compile-time configuration of the NUCLEO-H753ZI BT.656 autofocus app.
 *
 * All board / camera assumptions are collected here so they can be verified
 * or adjusted in one place. See Docs/HARDWARE.md for the wiring table.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Device macros (GPIOB, USART3, ...) used below. */
#include "stm32h7xx_hal.h"

/* ------------------------------------------------------------------------- */
/* Board: NUCLEO-H753ZI (MB1137, STM32H753ZIT6)                              */
/* ------------------------------------------------------------------------- */
#define BOARD_NAME                  "NUCLEO-H753ZI"

#define BOARD_HSE_HZ                8000000UL
#define BOARD_SYSCLK_HZ             480000000UL
#define BOARD_HCLK_HZ               240000000UL
#define BOARD_PCLK1_HZ              120000000UL   /* APB1: USART3 kernel clock */

/* VCP (ST-LINK Virtual COM Port) = USART3 on PD8 (TX) / PD9 (RX), AF7 */
#define VCP_UART_INSTANCE           USART3
#define VCP_UART_IRQn               USART3_IRQn
#define VCP_UART_BAUD               921600UL

/* On-board LEDs: active high */
#define BSP_LED_GREEN_PORT          GPIOB
#define BSP_LED_GREEN_PIN           GPIO_PIN_0
#define BSP_LED_BLUE_PORT           GPIOB
#define BSP_LED_BLUE_PIN            GPIO_PIN_7
#define BSP_LED_RED_PORT            GPIOB
#define BSP_LED_RED_PIN             GPIO_PIN_14

/* ------------------------------------------------------------------------- */
/* BT.656 video input: PAL 625/50, 8-bit 4:2:2 embedded-sync                   */
/* ------------------------------------------------------------------------- */
#define BT656_FIELD_WIDTH           720u
#define BT656_FIELD_HEIGHT          288u          /* one PAL field */
#define BT656_LINE_BYTES            (BT656_FIELD_WIDTH * 2u) /* Cb Y Cr Y = 1440 */
#define BT656_RAW_BYTES             (BT656_FIELD_WIDTH * BT656_FIELD_HEIGHT * 2u) /* 414720 */
#define BT656_RAW_WORDS             (BT656_RAW_BYTES / 4u)   /* 103680 (DCMI DMA length) */

/* Embedded sync codes (DCMI mode 1, ITU-R BT.656 compatible):
 *   FSC=0xFF, FEC=0xFF, FSU=0, FEU=0
 *   LSC=0x80 (SAV active, F=0), LEC=0x9D (EAV active, F=0)
 *   LSU=LEU=0xB8 -> compare bit7 (1), bit5 V=0, bit4 H, bit3 P3;
 *                   F bit (bit6) and F-dependent protection bits are ignored,
 *                   so both interlaced fields are accepted.
 */
#define BT656_SYNC_FSC              0xFFu
#define BT656_SYNC_FEC              0xFFu
#define BT656_SYNC_FSC_UNMASK       0x00u
#define BT656_SYNC_FEC_UNMASK       0x00u
#define BT656_SYNC_LSC              0x80u
#define BT656_SYNC_LEC              0x9Du
#define BT656_SYNC_LSC_UNMASK       0xB8u
#define BT656_SYNC_LEC_UNMASK       0xB8u

/* DCMI pixel clock polarity. BT.656 transmitters launch data on the falling
 * edge; the receiver samples on the rising edge. Change to FALLING if the
 * decoder / cable inversions require it (verify with 'dump'). */
#define BT656_PCK_POLARITY_RISING   1

/* Snapshot timeout while armed and waiting for a frame start */
#define CAPTURE_SIGNAL_TIMEOUT_MS   500u

/* Wait after the DCMI frame interrupt so the last DMA FIFO words land in
 * memory before the CPU reads the raw buffer. */
#define CAPTURE_DMA_DRAIN_MS        1u

/* ------------------------------------------------------------------------- */
/* Default focus metric / autofocus parameters                                  */
/* ------------------------------------------------------------------------- */
#define FOCUS_ROI_CENTER_PERCENT    50u           /* central 50% of width & height */

#define AF_DEFAULT_SCAN_MIN         0
#define AF_DEFAULT_SCAN_MAX         1000
#define AF_DEFAULT_COARSE_STEP      100
#define AF_DEFAULT_FINE_STEP        20
#define AF_DEFAULT_SETTLE_MS        40u
#define AF_DEFAULT_SETTLE_FRAMES    2u
#define AF_DEFAULT_AVG_FRAMES       3u
#define AF_DEFAULT_TIMEOUT_MS       2500u
#define AF_MAX_POINTS               64u           /* per sweep phase */
#define AF_MEASURE_RETRIES          2u            /* per point, after first try */

/* Synthetic source used to validate the sweep logic without a camera/motor.
 * The simulated score peaks at AF_SIM_DEFAULT_FOCUS_POS and has a Lorentzian
 * width of AF_SIM_PEAK_WIDTH positions. */
#define AF_SIM_DEFAULT_FOCUS_POS    500
#define AF_SIM_PEAK_WIDTH           180.0
#define AF_SIM_DEFAULT_NOISE_PCT    1.0

/* Telemetry defaults */
#define TELEMETRY_STREAM_DEFAULT    0u            /* streaming off until requested */
#define TELEMETRY_STREAM_PERIOD_MS  200u
#define TELEMETRY_LINE_MAX          320u

/* CLI line buffer */
#define CLI_LINE_MAX                96u
#define CLI_MAX_TOKENS              8u
#define UART_RX_RING_SIZE           512u

#endif /* APP_CONFIG_H */
