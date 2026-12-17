/**
 * @file    focus_capture.h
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

typedef struct
{
  focus_metric_result_t metric;       /*!< metric values for this field          */
  uint32_t              capture_us;   /*!< arm .. luma ready, DWT based          */
  uint32_t              metric_us;    /*!< focus metric computation time         */
  uint32_t              sequence;     /*!< successful field counter              */
} focus_capture_result_t;

typedef struct
{
  uint32_t frames_ok;
  uint32_t timeouts;
  uint32_t errors;
  int32_t  last_error;                /*!< last return/error code                */
} focus_capture_stats_t;

/**
 * @brief Initialise DCMI + DMA2 Stream3 + the luma buffer.
 * @return 0 on success, negative on error.
 */
int focus_capture_init(void);

/**
 * @brief Capture exactly one field and extract its luma plane.
 * @return 0 on success, negative on timeout/error.
 */
int focus_capture_field(void);

/**
 * @brief Capture one field and compute the focus metric.
 * @param roi              Region of interest (clipped by focus_metric).
 * @param compute_laplacian Also compute the Laplacian variance.
 * @param out              Result, capture timing and metric values.
 * @return 0 on success, negative on timeout/error.
 */
int focus_capture_measure(const focus_roi_t *roi, bool compute_laplacian,
                          focus_capture_result_t *out);

/** @return luma plane of the last successful field (720x288 by default). */
const uint8_t *focus_capture_luma(void);

uint16_t focus_capture_width(void);
uint16_t focus_capture_height(void);

void focus_capture_get_stats(focus_capture_stats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_CAPTURE_H */
