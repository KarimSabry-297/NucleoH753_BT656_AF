/**
 * @file    focus_capture.h
 * @ingroup services
 * @brief   Services: one-shot BT.656 field capture + luma extraction + focus
 *          metric evaluation.
 */
#ifndef FOCUS_CAPTURE_H
#define FOCUS_CAPTURE_H

#include <stdint.h>

#include "focus_metric.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup focus_capture Field capture orchestration
 * @ingroup services
 * @brief Arms the DCMI, waits for one field, extracts luma and computes metrics.
 * @{
 */

/** @brief Result of one captured and measured field. */
typedef struct
{
  focus_metric_result_t metric;      /**< Metric values for this field */
  uint32_t              capture_us;  /**< Arm .. luma ready, DWT based */
  uint32_t              metric_us;   /**< Focus metric computation time */
  uint32_t              sequence;    /**< Successful field counter */
} focus_capture_result_t;

/** @brief Driver statistics accumulated since @ref focus_capture_init. */
typedef struct
{
  uint32_t frames_ok;   /**< Successfully captured fields */
  uint32_t timeouts;    /**< Fields aborted by the signal timeout */
  uint32_t errors;      /**< Arm, DCMI error or disarm failures */
  int32_t  last_error;  /**< Last return/error code, 0 after success */
} focus_capture_stats_t;

/**
 * @brief Initialise DCMI + DMA2 Stream3 + the luma buffer.
 * @return 0 on success, negative on error.
 */
int focus_capture_init(void);

/**
 * @brief Capture exactly one field and extract its luma plane.
 * @return 0 on success, negative on error:
 *         -1 not initialised, -2 arm failed, -3 signal timeout,
 *         -4 DCMI error callback, -5 disarm failed.
 */
int focus_capture_field(void);

/**
 * @brief Capture one field and compute the focus metric.
 * @param roi               Region of interest (clipped by focus_metric).
 * @param compute_laplacian Also compute the Laplacian variance.
 * @param out               Result, capture timing and metric values.
 * @return 0 on success, negative on timeout/error.
 */
int focus_capture_measure(const focus_roi_t *roi, bool compute_laplacian,
                          focus_capture_result_t *out);

/**
 * @brief Access the luma plane of the last successful field.
 * @return Pointer to the 720x288 luma buffer in D2 SRAM.
 */
const uint8_t *focus_capture_luma(void);

/** @brief Captured field width in pixels. @return 720 for PAL. */
uint16_t focus_capture_width(void);

/** @brief Captured field height in lines. @return 288 for one PAL field. */
uint16_t focus_capture_height(void);

/**
 * @brief Copy the accumulated capture statistics.
 * @param out Destination structure; ignored when NULL.
 */
void focus_capture_get_stats(focus_capture_stats_t *out);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_CAPTURE_H */
