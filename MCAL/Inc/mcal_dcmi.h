/**
 * @file    mcal_dcmi.h
 * @brief   MCAL: DCMI + DMA2 Stream3 snapshot capture in embedded-sync BT.656.
 */
#ifndef MCAL_DCMI_H
#define MCAL_DCMI_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  uint32_t *buffer;          /**< Destination, 32-bit aligned, in non-cacheable RAM */
  uint32_t  length_words;    /**< Total number of 32-bit words per field snapshot */
  uint8_t   sync_fsc;
  uint8_t   sync_lsc;
  uint8_t   sync_lec;
  uint8_t   sync_fec;
  uint8_t   sync_fsu;
  uint8_t   sync_lsu;
  uint8_t   sync_leu;
  uint8_t   sync_feu;
  bool      pck_rising;      /**< true = sample on PIXCLK rising edge */
} mcal_dcmi_config_t;

typedef void (*mcal_dcmi_frame_cb_t)(void *ctx);
typedef void (*mcal_dcmi_error_cb_t)(void *ctx, uint32_t error_code);

/** Install application callbacks (called from interrupt context, keep short). */
void mcal_dcmi_set_callbacks(mcal_dcmi_frame_cb_t frame_cb,
                             mcal_dcmi_error_cb_t error_cb,
                             void *ctx);

/**
 * @brief Configure GPIO, DMA2 Stream3, NVIC and the DCMI peripheral.
 * @return 0 on success, negative on error.
 */
int mcal_dcmi_init(const mcal_dcmi_config_t *cfg);

/**
 * @brief Arm one snapshot capture.
 *
 * Stops any previous session, then starts a snapshot DMA transfer of
 * cfg.length_words 32-bit words. HAL_DCMI_Start_DMA automatically switches
 * to DMA double-buffer mode when length_words > 0xFFFF.
 *
 * @return 0 on success, negative on error.
 */
int mcal_dcmi_arm(void);

/** Stop capture and abort any DMA activity. @return 0 on success. */
int mcal_dcmi_disarm(void);

/** @return true while the DMA stream is still enabled (data in flight). */
bool mcal_dcmi_dma_active(void);

/** @return true if the DMA stream reported a transfer error flag (TEIF). */
bool mcal_dcmi_dma_error_flag(void);

/** @return HAL DCMI state (HAL_DCMI_STATE_READY == 0x02). */
uint32_t mcal_dcmi_hal_state(void);

/** DCMI interrupt entry point (called from stm32h7xx_it.c). */
void mcal_dcmi_irq_handler(void);

/** DMA2 Stream3 interrupt entry point (called from stm32h7xx_it.c). */
void mcal_dcmi_dma_irq_handler(void);

#endif /* MCAL_DCMI_H */
