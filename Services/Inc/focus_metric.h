/**
 * @file    focus_metric.h
 * @brief   Pure-C focus measures for autofocus (host-testable, no HAL).
 *
 * Primary metric : Tenengrad / Sobel gradient energy
 *                  tenengrad = mean(Gx^2 + Gy^2) over the ROI interior
 *                  sobel_rms = sqrt(tenengrad / 2)  (RMS gradient per axis)
 * Optional       : Laplacian variance (4-neighbour kernel) over ROI interior
 * Reference      : ROI mean and standard deviation of luma (contrast)
 *
 * All accumulations are done in 64-bit integers to avoid overflow on
 * high-contrast scenes; normalization to double happens once per frame.
 */
#ifndef FOCUS_METRIC_H
#define FOCUS_METRIC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum
{
  FOCUS_METRIC_TENENGRAD = 0,   /*!< primary, Tenengrad/Sobel energy */
  FOCUS_METRIC_LAPLACIAN = 1    /*!< optional, Laplacian variance      */
} focus_metric_kind_t;

/** Region of interest in pixels, clipped to the image at compute time. */
typedef struct
{
  uint16_t x;
  uint16_t y;
  uint16_t w;
  uint16_t h;
} focus_roi_t;

/** Per-frame focus result. */
typedef struct
{
  double   tenengrad;            /*!< mean(Gx^2 + Gy^2) over ROI interior      */
  double   sobel_rms;            /*!< sqrt(tenengrad / 2)                      */
  double   laplacian_variance;   /*!< variance of 4-neighbour Laplacian        */
  double   mean_luma;            /*!< ROI mean luma                            */
  double   std_luma;             /*!< ROI luma standard deviation (contrast)    */
  uint32_t grad_pixels;          /*!< interior pixels used for gradients       */
  uint32_t roi_pixels;           /*!< pixels inside the clipped ROI            */
  uint64_t tenengrad_sum;        /*!< raw sum(Gx^2 + Gy^2), 64-bit             */
  int64_t  laplacian_sum;        /*!< raw sum(L)                               */
  uint64_t laplacian_sq_sum;     /*!< raw sum(L^2)                             */
  uint64_t luma_sum;             /*!< raw sum(Y)                               */
  uint64_t luma_sq_sum;          /*!< raw sum(Y^2)                             */
} focus_metric_result_t;

/** Full-image ROI. */
void focus_roi_full(uint16_t width, uint16_t height, focus_roi_t *roi);

/**
 * @brief Central ROI: percent % of width and height, centred.
 *        E.g. percent=50 on 720x288 -> x=180, y=72, w=360, h=144.
 */
void focus_roi_center(uint16_t width, uint16_t height, uint8_t percent,
                      focus_roi_t *roi);

/** @return true if ROI is non-empty and lies at least partially in the image. */
bool focus_roi_valid(const focus_roi_t *roi, uint16_t width, uint16_t height);

/**
 * @brief Compute focus metrics for a luma image.
 *
 * The ROI is clipped to the image. Gradient / Laplacian metrics are
 * evaluated on the ROI interior (one-pixel border excluded so the 3x3
 * neighbourhood is inside the ROI). Luma statistics cover the full clipped
 * ROI. If compute_laplacian is false, Laplacian fields are zero.
 */
void focus_metric_compute(const uint8_t *luma, uint16_t width, uint16_t height,
                          const focus_roi_t *roi, bool compute_laplacian,
                          focus_metric_result_t *out);

/** @return the score used for autofocus peak search for the given kind. */
double focus_metric_score(const focus_metric_result_t *result,
                          focus_metric_kind_t kind);

/** @return "tenengrad" or "laplacian" string for telemetry. */
const char *focus_metric_kind_name(focus_metric_kind_t kind);

/** Built-in synthetic self-test (flat/step/sharp-blur/ROI/64-bit). @return 1 pass. */
int focus_metric_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_METRIC_H */
