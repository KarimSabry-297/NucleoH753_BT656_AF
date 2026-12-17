/**
 * @file    mcal_dcmi.h
 * @ingroup mcal
 * @brief   MCAL: DCMI + DMA2 Stream3 snapshot capture in embedded-sync BT.656.
 */
#ifndef MCAL_DCMI_H
#define MCAL_DCMI_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_dcmi DCMI + DMA2 field capture
 * @ingroup mcal
 * @brief One-shot snapshot capture of BT.656 fields into AXI SRAM.
 * @{
 */

/** @brief DCMI + DMA2 Stream3 configuration supplied by @ref focus_capture_init. */
typedef struct
{
  uint32_t *buffer;          /**< Destination, 32-bit aligned, in non-cacheable RAM */
  uint32_t  length_words;    /**< Total number of 32-bit words per field snapshot */
  uint8_t   sync_fsc;        /**< Frame Start Code compare value */
  uint8_t   sync_lsc;        /**< Line Start Code (SAV) compare value */
  uint8_t   sync_lec;        /**< Line End Code (EAV) compare value */
  uint8_t   sync_fec;        /**< Frame End Code compare value */
  uint8_t   sync_fsu;        /**< Frame Start Code unmask (bits ignored in compare) */
  uint8_t   sync_lsu;        /**< Line Start Code unmask (bits ignored in compare) */
  uint8_t   sync_leu;        /**< Line End Code unmask (bits ignored in compare) */
  uint8_t   sync_feu;        /**< Frame End Code unmask (bits ignored in compare) */
  bool      pck_rising;      /**< true = sample on PIXCLK rising edge */
} mcal_dcmi_config_t;

/** @brief Called from the DCMI frame interrupt when a field snapshot completes. */
typedef void (*mcal_dcmi_frame_cb_t)(void *ctx);

/** @brief Called from the DCMI error callback with @c hdcmi.ErrorCode. */
typedef void (*mcal_dcmi_error_cb_t)(void *ctx, uint32_t error_code);

/**
 * @brief Install application callbacks.
 * @param frame_cb Callback for frame completion, or NULL.
 * @param error_cb Callback for DCMI transfer errors, or NULL.
 * @param ctx      Opaque pointer passed back to both callbacks.
 *
 * @warning The callbacks run in interrupt context; keep them short.
 */
void mcal_dcmi_set_callbacks(mcal_dcmi_frame_cb_t frame_cb,
                             mcal_dcmi_error_cb_t error_cb,
                             void *ctx);

/**
 * @brief Configure GPIO, DMA2 Stream3, NVIC and the DCMI peripheral.
 * @param cfg Capture configuration; @c cfg->buffer must be non-NULL and
 *            @c cfg->length_words must be greater than zero.
 * @return 0 on success, negative on error.
 */
int mcal_dcmi_init(const mcal_dcmi_config_t *cfg);

/**
 * @brief Arm one snapshot capture.
 *
 * Stops any previous session, then starts a snapshot DMA transfer of
 * @c cfg.length_words 32-bit words. HAL_DCMI_Start_DMA automatically switches
 * to DMA double-buffer mode when @c length_words > 0xFFFF.
 *
 * @return 0 on success, negative on error:
 *         -1 = not initialised, -2 = HAL start failure.
 */
int mcal_dcmi_arm(void);

/**
 * @brief Stop capture and abort any DMA activity.
 * @return 0 on success, -1 if not initialised, -2 on HAL failure.
 */
int mcal_dcmi_disarm(void);

/** @brief Check whether the DMA stream is still enabled. @return true while a transfer is active. */
bool mcal_dcmi_dma_active(void);

/** @brief Check the DMA stream transfer-error flag. @return true if TEIF is set. */
bool mcal_dcmi_dma_error_flag(void);

/** @brief Read the HAL DCMI state. @return HAL DCMI state value (@c HAL_DCMI_STATE_READY == 0x02). */
uint32_t mcal_dcmi_hal_state(void);

/** @brief DCMI interrupt entry point (called from stm32h7xx_it.c). */
void mcal_dcmi_irq_handler(void);

/** @brief DMA2 Stream3 interrupt entry point (called from stm32h7xx_it.c). */
void mcal_dcmi_dma_irq_handler(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_DCMI_H */
