/**
 * @file    focus_metric.h
 * @ingroup services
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

/**
 * @defgroup focus_metric Focus metrics & ROI
 * @ingroup services
 * @brief Tenengrad/Sobel, Laplacian variance and luma statistics over an ROI.
 * @{
 */

/** @brief Selects which score drives the autofocus peak search. */
typedef enum
{
  FOCUS_METRIC_TENENGRAD = 0,   /**< Primary: Tenengrad/Sobel gradient energy */
  FOCUS_METRIC_LAPLACIAN = 1    /**< Optional: Laplacian variance */
} focus_metric_kind_t;

/** @brief Region of interest in pixels, clipped to the image at compute time. */
typedef struct
{
  uint16_t x;  /**< Left edge in pixels */
  uint16_t y;  /**< Top edge in pixels */
  uint16_t w;  /**< Width in pixels */
  uint16_t h;  /**< Height in pixels */
} focus_roi_t;

/** @brief Per-frame focus result and reference luma statistics. */
typedef struct
{
  double   tenengrad;            /**< mean(Gx^2 + Gy^2) over ROI interior */
  double   sobel_rms;            /**< sqrt(tenengrad / 2) */
  double   laplacian_variance;   /**< Variance of the 4-neighbour Laplacian */
  double   mean_luma;            /**< ROI mean luma */
  double   std_luma;             /**< ROI luma standard deviation (contrast) */
  uint32_t grad_pixels;          /**< Interior pixels used for gradients */
  uint32_t roi_pixels;           /**< Pixels inside the clipped ROI */
  uint64_t tenengrad_sum;        /**< Raw sum(Gx^2 + Gy^2), 64-bit */
  int64_t  laplacian_sum;        /**< Raw sum(L), 64-bit */
  uint64_t laplacian_sq_sum;     /**< Raw sum(L^2), 64-bit */
  uint64_t luma_sum;             /**< Raw sum(Y), 64-bit */
  uint64_t luma_sq_sum;          /**< Raw sum(Y^2), 64-bit */
} focus_metric_result_t;

/**
 * @brief Build an ROI covering the full image.
 * @param width  Image width in pixels.
 * @param height Image height in lines.
 * @param roi    Destination ROI.
 */
void focus_roi_full(uint16_t width, uint16_t height, focus_roi_t *roi);

/**
 * @brief Build a central ROI covering @p percent of width and height.
 *
 * For example, @c percent=50 on 720x288 gives x=180, y=72, w=360, h=144.
 *
 * @param width   Image width in pixels.
 * @param height  Image height in lines.
 * @param percent Percentage in 1..100; values above 100 are clamped.
 * @param roi     Destination ROI.
 */
void focus_roi_center(uint16_t width, uint16_t height, uint8_t percent,
                      focus_roi_t *roi);

/**
 * @brief Check that an ROI is non-empty and starts inside the image.
 * @param roi    ROI to check.
 * @param width  Image width in pixels.
 * @param height Image height in lines.
 * @return true if the ROI is valid.
 */
bool focus_roi_valid(const focus_roi_t *roi, uint16_t width, uint16_t height);

/**
 * @brief Compute focus metrics for a luma image.
 *
 * The ROI is clipped to the image. Gradient / Laplacian metrics are
 * evaluated on the ROI interior (one-pixel border excluded so the 3x3
 * neighbourhood is inside the ROI). Luma statistics cover the full clipped
 * ROI. If @p compute_laplacian is false, Laplacian fields are zero.
 *
 * @param luma              Luma plane (width*height bytes).
 * @param width             Image width in pixels.
 * @param height            Image height in lines.
 * @param roi               Region of interest (clipped internally).
 * @param compute_laplacian Also compute Laplacian variance.
 * @param out               Result structure, zero-initialised first.
 */
void focus_metric_compute(const uint8_t *luma, uint16_t width, uint16_t height,
                          const focus_roi_t *roi, bool compute_laplacian,
                          focus_metric_result_t *out);

/**
 * @brief Extract the autofocus score from a metric result.
 * @param result Metric result.
 * @param kind   Requested score: Tenengrad or Laplacian variance.
 * @return Selected score, or 0.0 when @p result is NULL.
 */
double focus_metric_score(const focus_metric_result_t *result,
                          focus_metric_kind_t kind);

/**
 * @brief Return the canonical telemetry name of a metric kind.
 * @param kind Metric selector.
 * @return "laplacian" or "tenengrad".
 */
const char *focus_metric_kind_name(focus_metric_kind_t kind);

/**
 * @brief Built-in synthetic self-test (flat/step/sharp-blur/ROI/64-bit).
 * @return 1 on pass, 0 on failure.
 */
int focus_metric_selftest(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_METRIC_H */
