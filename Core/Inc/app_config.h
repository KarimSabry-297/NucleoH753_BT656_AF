/**
 * @file    app_config.h
 * @ingroup core
 * @brief   Compile-time configuration of the NUCLEO-H753ZI BT.656 autofocus app.
 *
 * All board, clock, video, capture, autofocus and host-interface assumptions
 * are collected here so they can be verified or adjusted in one place.
 * See @ref hardware and Docs/HARDWARE.md for the wiring table.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Device macros (GPIOB, USART3, ...) used below. */
#include "stm32h7xx_hal.h"

/* ------------------------------------------------------------------------- */
/* Board: NUCLEO-H753ZI (MB1137, STM32H753ZIT6)                              */
/* ------------------------------------------------------------------------- */

/** @brief Human-readable board name reported in status telemetry. */
#define BOARD_NAME                  "NUCLEO-H753ZI"

/** @brief HSE clock in Hz: 8 MHz ST-LINK MCO driven into PH0 (HSE bypass). */
#define BOARD_HSE_HZ                8000000UL
/** @brief Target SYSCLK in Hz (PLL1 output, VOS0). */
#define BOARD_SYSCLK_HZ             480000000UL
/** @brief Target AXI/HCLK in Hz (SYSCLK / 2). */
#define BOARD_HCLK_HZ               240000000UL
/** @brief Target APB1 peripheral clock in Hz (HCLK / 2), USART3 kernel clock. */
#define BOARD_PCLK1_HZ              120000000UL

/* VCP (ST-LINK Virtual COM Port) = USART3 on PD8 (TX) / PD9 (RX), AF7 */
/** @brief UART peripheral used for the ST-LINK Virtual COM Port. */
#define VCP_UART_INSTANCE           USART3
/** @brief NVIC interrupt number of the VCP UART. */
#define VCP_UART_IRQn               USART3_IRQn
/** @brief Default VCP baud rate in bit/s (8N1, no flow control). */
#define VCP_UART_BAUD               921600UL

/* On-board LEDs: active high */
/** @brief GPIO port of LD1 (green user LED). */
#define BSP_LED_GREEN_PORT          GPIOB
/** @brief GPIO pin of LD1 (green user LED). */
#define BSP_LED_GREEN_PIN           GPIO_PIN_0
/** @brief GPIO port of LD2 (blue user LED). */
#define BSP_LED_BLUE_PORT           GPIOB
/** @brief GPIO pin of LD2 (blue user LED). */
#define BSP_LED_BLUE_PIN            GPIO_PIN_7
/** @brief GPIO port of LD3 (red user LED). */
#define BSP_LED_RED_PORT            GPIOB
/** @brief GPIO pin of LD3 (red user LED). */
#define BSP_LED_RED_PIN             GPIO_PIN_14

/* ------------------------------------------------------------------------- */
/* BT.656 video input: PAL 625/50, 8-bit 4:2:2 embedded-sync                   */
/* ------------------------------------------------------------------------- */

/** @brief Active luma samples per PAL field line (720 pixels). */
#define BT656_FIELD_WIDTH           720u
/** @brief Active lines in one PAL 625/50 field (288 lines). */
#define BT656_FIELD_HEIGHT          288u          /* one PAL field */
/** @brief Bytes per captured line in Cb Y Cr Y order (1440 bytes). */
#define BT656_LINE_BYTES            (BT656_FIELD_WIDTH * 2u) /* Cb Y Cr Y = 1440 */
/** @brief Raw snapshot size in bytes (720 x 288 x 2 = 414,720 bytes). */
#define BT656_RAW_BYTES             (BT656_FIELD_WIDTH * BT656_FIELD_HEIGHT * 2u) /* 414720 */
/** @brief Raw snapshot size in 32-bit DMA words (103,680 words). */
#define BT656_RAW_WORDS             (BT656_RAW_BYTES / 4u)   /* 103680 (DCMI DMA length) */

/* Embedded sync codes (DCMI mode 1, ITU-R BT.656 compatible):
 *   FSC=0xFF, FEC=0xFF, FSU=0, FEU=0
 *   LSC=0x80 (SAV active, F=0), LEC=0x9D (EAV active, F=0)
 *   LSU=LEU=0xB8 -> compare bit7 (1), bit5 V=0, bit4 H, bit3 P3;
 *                   F bit (bit6) and F-dependent protection bits are ignored,
 *                   so both interlaced fields are accepted.
 */
/** @brief DCMI Frame Start Code value (disabled; 0xFF = all unused codes). */
#define BT656_SYNC_FSC              0xFFu
/** @brief DCMI Frame End Code value (0xFF = all unused codes). */
#define BT656_SYNC_FEC              0xFFu
/** @brief Mask for the Frame Start Code comparison (all bits masked out). */
#define BT656_SYNC_FSC_UNMASK       0x00u
/** @brief Mask for the Frame End Code comparison (all bits masked out). */
#define BT656_SYNC_FEC_UNMASK       0x00u
/** @brief DCMI Line Start Code (SAV) value for an active line. */
#define BT656_SYNC_LSC              0x80u
/** @brief DCMI Line End Code (EAV) value for an active line. */
#define BT656_SYNC_LEC              0x9Du
/** @brief Mask selecting the compared SAV bits (1, V=0, H, P3). */
#define BT656_SYNC_LSC_UNMASK       0xB8u
/** @brief Mask selecting the compared EAV bits (1, V=0, H, P3). */
#define BT656_SYNC_LEC_UNMASK       0xB8u

/**
 * @brief DCMI pixel clock polarity: 1 = sample on PIXCLK rising edge.
 *
 * BT.656 transmitters launch data on the falling edge; the receiver samples
 * on the rising edge. Change to 0 if the decoder / cable inversions require
 * it (verify with the `dump` command).
 */
#define BT656_PCK_POLARITY_RISING   1

/** @brief Timeout while armed and waiting for a field-start interrupt (ms). */
#define CAPTURE_SIGNAL_TIMEOUT_MS   500u

/**
 * @brief Wait after the DCMI frame interrupt so the last DMA FIFO words land
 *        in memory before the CPU reads the raw buffer (ms).
 */
#define CAPTURE_DMA_DRAIN_MS        1u

/* ------------------------------------------------------------------------- */
/* Default focus metric / autofocus parameters                                 */
/* ------------------------------------------------------------------------- */

/** @brief Default central ROI size as a percentage of width and height. */
#define FOCUS_ROI_CENTER_PERCENT    50u           /* central 50% of width & height */

/** @brief Default minimum scan position (logical motor units). */
#define AF_DEFAULT_SCAN_MIN         0
/** @brief Default maximum scan position (logical motor units). */
#define AF_DEFAULT_SCAN_MAX         1000
/** @brief Default coarse pass step between positions. */
#define AF_DEFAULT_COARSE_STEP      100
/** @brief Default fine pass step between positions. */
#define AF_DEFAULT_FINE_STEP        20
/** @brief Default settling delay after each move (ms). */
#define AF_DEFAULT_SETTLE_MS        40u
/** @brief Legacy settle setting in frames (kept for compatibility). */
#define AF_DEFAULT_SETTLE_FRAMES    2u
/** @brief Default number of frames averaged per sweep point. */
#define AF_DEFAULT_AVG_FRAMES       3u
/** @brief Default timeout used by legacy blocking capture experiments (ms). */
#define AF_DEFAULT_TIMEOUT_MS       2500u
/** @brief Maximum number of positions stored per coarse or fine phase. */
#define AF_MAX_POINTS               64u           /* per sweep phase */
/** @brief Default per-point measurement retries after the first failure. */
#define AF_MEASURE_RETRIES          2u            /* per point, after first try */

/* Synthetic source used to validate the sweep logic without a camera/motor. */
/** @brief Default synthetic focus peak position (logical motor units). */
#define AF_SIM_DEFAULT_FOCUS_POS    500
/** @brief Lorentzian half-width of the synthetic focus peak (motor units). */
#define AF_SIM_PEAK_WIDTH           180.0
/** @brief Default multiplicative noise amplitude for the synthetic source (%). */
#define AF_SIM_DEFAULT_NOISE_PCT    1.0

/* Telemetry defaults */
/** @brief Periodic FRAME telemetry streaming default: 0 = off, 1 = on. */
#define TELEMETRY_STREAM_DEFAULT    0u            /* streaming off until requested */
/** @brief Default periodic FRAME streaming period (ms). */
#define TELEMETRY_STREAM_PERIOD_MS  200u
/** @brief Maximum telemetry line buffer size including the terminating NUL. */
#define TELEMETRY_LINE_MAX          320u

/* CLI line buffer */
/** @brief Maximum CLI input line length including the terminating NUL. */
#define CLI_LINE_MAX                96u
/** @brief Maximum tokens parsed from one CLI line (command + arguments). */
#define CLI_MAX_TOKENS              8u
/** @brief UART interrupt receive ring-buffer size in bytes. */
#define UART_RX_RING_SIZE           512u

#endif /* APP_CONFIG_H */
