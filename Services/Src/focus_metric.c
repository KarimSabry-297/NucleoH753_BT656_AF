/**
 * @file    focus_metric.c
 * @ingroup focus_metric
 * @brief   Pure-C focus measures: Tenengrad/Sobel, Laplacian variance,
 *          luma mean/std, ROI handling, synthetic self-test.
 */
#include "focus_metric.h"
#include <math.h>
#include <string.h>

void focus_roi_full(uint16_t width, uint16_t height, focus_roi_t *roi)
{
  if (roi == NULL)
  {
    return;
  }
  roi->x = 0u;
  roi->y = 0u;
  roi->w = width;
  roi->h = height;
}

void focus_roi_center(uint16_t width, uint16_t height, uint8_t percent,
                      focus_roi_t *roi)
{
  uint32_t rw;
  uint32_t rh;

  if (roi == NULL)
  {
    return;
  }
  if (percent > 100u)
  {
    percent = 100u;
  }
  rw = ((uint32_t)width * percent) / 100u;
  rh = ((uint32_t)height * percent) / 100u;
  roi->w = (uint16_t)rw;
  roi->h = (uint16_t)rh;
  roi->x = (uint16_t)(((uint32_t)width - rw) / 2u);
  roi->y = (uint16_t)(((uint32_t)height - rh) / 2u);
}

bool focus_roi_valid(const focus_roi_t *roi, uint16_t width, uint16_t height)
{
  if ((roi == NULL) || (roi->w == 0u) || (roi->h == 0u))
  {
    return false;
  }
  if ((roi->x >= width) || (roi->y >= height))
  {
    return false;
  }
  return true;
}

double focus_metric_score(const focus_metric_result_t *result,
                          focus_metric_kind_t kind)
{
  if (result == NULL)
  {
    return 0.0;
  }
  return (kind == FOCUS_METRIC_LAPLACIAN) ? result->laplacian_variance
                                          : result->tenengrad;
}

const char *focus_metric_kind_name(focus_metric_kind_t kind)
{
  return (kind == FOCUS_METRIC_LAPLACIAN) ? "laplacian" : "tenengrad";
}

static uint32_t clamp_u32(uint32_t v, uint32_t hi)
{
  return (v > hi) ? hi : v;
}

void focus_metric_compute(const uint8_t *luma, uint16_t width, uint16_t height,
                          const focus_roi_t *roi, bool compute_laplacian,
                          focus_metric_result_t *out)
{
  uint32_t x0, y0, x1, y1;
  uint32_t rw, rh;
  uint32_t x, y;
  uint64_t luma_sum = 0u;
  uint64_t luma_sq_sum = 0u;
  uint64_t ten_sum = 0u;
  int64_t  lap_sum = 0;
  uint64_t lap_sq_sum = 0u;
  uint64_t grad_pixels = 0u;

  if (out == NULL)
  {
    return;
  }
  memset(out, 0, sizeof(*out));
  if ((luma == NULL) || (roi == NULL) || (width == 0u) || (height == 0u))
  {
    return;
  }

  /* Clip ROI to the image. */
  x0 = clamp_u32(roi->x, width);
  y0 = clamp_u32(roi->y, height);
  x1 = clamp_u32((uint32_t)roi->x + (uint32_t)roi->w, width);
  y1 = clamp_u32((uint32_t)roi->y + (uint32_t)roi->h, height);
  if ((x1 <= x0) || (y1 <= y0))
  {
    return;
  }
  rw = x1 - x0;
  rh = y1 - y0;

  /* Luma statistics over the whole clipped ROI. */
  for (y = y0; y < y1; y++)
  {
    const uint8_t *row = luma + ((uint32_t)y * width);
    for (x = x0; x < x1; x++)
    {
      uint32_t p = row[x];
      luma_sum += p;
      luma_sq_sum += (uint64_t)(p * p);
    }
  }

  /* Gradient + Laplacian over the ROI interior (border excluded). */
  if ((rw >= 3u) && (rh >= 3u))
  {
    for (y = y0 + 1u; y < (y1 - 1u); y++)
    {
      const uint8_t *r0 = luma + ((uint32_t)(y - 1u) * width);
      const uint8_t *r1 = luma + ((uint32_t)y * width);
      const uint8_t *r2 = luma + ((uint32_t)(y + 1u) * width);
      for (x = x0 + 1u; x < (x1 - 1u); x++)
      {
        int32_t p00 = r0[x - 1u], p01 = r0[x], p02 = r0[x + 1u];
        int32_t p10 = r1[x - 1u], p11 = r1[x], p12 = r1[x + 1u];
        int32_t p20 = r2[x - 1u], p21 = r2[x], p22 = r2[x + 1u];
        int32_t gx = (p02 + (2 * p12) + p22) - (p00 + (2 * p10) + p20);
        int32_t gy = (p20 + (2 * p21) + p22) - (p00 + (2 * p01) + p02);
        uint32_t mag2 = (uint32_t)((gx * gx) + (gy * gy));

        ten_sum += mag2;
        grad_pixels++;

        if (compute_laplacian)
        {
          int32_t lap = (4 * p11) - p01 - p21 - p10 - p12;
          lap_sum += lap;
          lap_sq_sum += (uint64_t)(lap * lap);
        }
      }
    }
  }

  out->roi_pixels = rw * rh;
  out->grad_pixels = (uint32_t)grad_pixels;
  out->luma_sum = luma_sum;
  out->luma_sq_sum = luma_sq_sum;
  out->tenengrad_sum = ten_sum;
  out->laplacian_sum = lap_sum;
  out->laplacian_sq_sum = lap_sq_sum;

  if (out->roi_pixels > 0u)
  {
    double n = (double)out->roi_pixels;
    double mean = (double)luma_sum / n;
    double var = ((double)luma_sq_sum / n) - (mean * mean);
    if (var < 0.0)
    {
      var = 0.0;
    }
    out->mean_luma = mean;
    out->std_luma = sqrt(var);
  }

  if (grad_pixels > 0u)
  {
    double gn = (double)grad_pixels;
    out->tenengrad = (double)ten_sum / gn;
    out->sobel_rms = sqrt(out->tenengrad * 0.5);

    if (compute_laplacian)
    {
      double lap_mean = (double)lap_sum / gn;
      double lap_var = ((double)lap_sq_sum / gn) - (lap_mean * lap_mean);
      if (lap_var < 0.0)
      {
        lap_var = 0.0;
      }
      out->laplacian_variance = lap_var;
    }
  }
}

/* ------------------------------------------------------------------------- */
/* Self-test                                                                  */
/* ------------------------------------------------------------------------- */
/** @brief Width in pixels of the synthetic self-test image. */
#define ST_W 192
/** @brief Height in lines of the synthetic self-test image. */
#define ST_H 192

static uint8_t s_st_img[ST_W * ST_H];
static uint8_t s_st_blur[ST_W * ST_H];

static void st_fill_const(uint8_t v)
{
  memset(s_st_img, v, sizeof(s_st_img));
}

static void st_fill_vstep(void)
{
  uint32_t x, y;
  for (y = 0u; y < ST_H; y++)
  {
    for (x = 0u; x < ST_W; x++)
    {
      s_st_img[(y * ST_W) + x] = (x >= (ST_W / 2u)) ? 255u : 0u;
    }
  }
}

static void st_fill_blocks(uint32_t block)
{
  uint32_t x, y;
  for (y = 0u; y < ST_H; y++)
  {
    for (x = 0u; x < ST_W; x++)
    {
      uint32_t cell = ((x / block) + (y / block)) & 1u;
      s_st_img[(y * ST_W) + x] = (cell != 0u) ? 255u : 0u;
    }
  }
}

static void st_blur5(void)
{
  uint32_t x, y;
  for (y = 0u; y < ST_H; y++)
  {
    for (x = 0u; x < ST_W; x++)
    {
      uint32_t sum = 0u;
      uint32_t cnt = 0u;
      int dy, dx;
      for (dy = -2; dy <= 2; dy++)
      {
        for (dx = -2; dx <= 2; dx++)
        {
          int yy = (int)y + dy;
          int xx = (int)x + dx;
          if ((yy >= 0) && (yy < ST_H) && (xx >= 0) && (xx < ST_W))
          {
            sum += s_st_img[(uint32_t)((yy * ST_W) + xx)];
            cnt++;
          }
        }
      }
      s_st_blur[(y * ST_W) + x] = (uint8_t)((sum + (cnt / 2u)) / cnt);
    }
  }
}

static int st_close(double a, double b, double rel)
{
  double diff = fabs(a - b);
  double scale = fabs(b);
  if (scale < 1e-9)
  {
    scale = 1e-9;
  }
  return diff <= (rel * scale);
}

int focus_metric_selftest(void)
{
  focus_roi_t full = {0u, 0u, ST_W, ST_H};
  focus_roi_t center;
  focus_metric_result_t r_flat, r_step, r_sharp, r_blur, r_roi, r_nolap;

  /* 1. Flat image -> zero gradient, zero Laplacian variance, zero std. */
  st_fill_const(128u);
  focus_metric_compute(s_st_img, ST_W, ST_H, &full, true, &r_flat);
  if ((r_flat.tenengrad != 0.0) || (r_flat.laplacian_variance != 0.0) ||
      (r_flat.std_luma != 0.0) || (r_flat.grad_pixels != 190u * 190u))
  {
    return 0;
  }

  /* 2. Vertical step -> analytic Tenengrad: two columns with |Gx| = 1020. */
  st_fill_vstep();
  focus_roi_center(ST_W, ST_H, 75u, &center);   /* 144x144 -> x=24,y=24 */
  focus_metric_compute(s_st_img, ST_W, ST_H, &center, true, &r_step);
  {
    /* interior is 142x142; columns x=95 and x=96 have Gx = 1020, Gy = 0 */
    double expected = (2.0 * 142.0 * 1020.0 * 1020.0) / (142.0 * 142.0);
    if (!st_close(r_step.tenengrad, expected, 1e-9))
    {
      return 0;
    }
    if (!st_close(r_step.sobel_rms, sqrt(expected * 0.5), 1e-9))
    {
      return 0;
    }
    if (!st_close(r_step.mean_luma, 255.0 * 0.5, 1e-9))
    {
      return 0;
    }
  }

  /* 3. Sharp 8-pixel checker blocks vs 5x5 box-blurred version. */
  st_fill_blocks(8u);
  focus_metric_compute(s_st_img, ST_W, ST_H, &full, true, &r_sharp);
  st_blur5();
  focus_metric_compute(s_st_blur, ST_W, ST_H, &full, true, &r_blur);
  if (!(r_sharp.tenengrad > (2.0 * r_blur.tenengrad)))
  {
    return 0;
  }
  if (!(r_sharp.laplacian_variance > (2.0 * r_blur.laplacian_variance)))
  {
    return 0;
  }
  if (!(r_sharp.std_luma > 1.5 * r_blur.std_luma))
  {
    return 0;
  }

  /* 4. ROI with Laplacian disabled. */
  focus_metric_compute(s_st_img, ST_W, ST_H, &full, false, &r_nolap);
  if ((r_nolap.laplacian_variance != 0.0) || (r_nolap.laplacian_sq_sum != 0u) ||
      (r_nolap.tenengrad != r_sharp.tenengrad))
  {
    return 0;
  }

  /* 5. ROI restriction: low-frequency gradient only in the left half. */
  {
    uint32_t x, y;
    for (y = 0u; y < ST_H; y++)
    {
      for (x = 0u; x < ST_W; x++)
      {
        s_st_img[(y * ST_W) + x] = (x < (ST_W / 2u)) ? (uint8_t)((x * 7u) & 0xFFu)
                                                     : 80u;
      }
    }
    focus_roi_t right = {ST_W / 2u, 0u, ST_W / 2u, ST_H};
    focus_metric_compute(s_st_img, ST_W, ST_H, &right, true, &r_roi);
    if ((r_roi.tenengrad != 0.0) || (r_roi.laplacian_variance != 0.0) ||
        !st_close(r_roi.mean_luma, 80.0, 1e-9))
    {
      return 0;
    }
  }

  /* 6. 64-bit accumulation: dense high-contrast 3px blocks; raw sum must
   *    exceed 2^32 and agree with the normalized double. */
  st_fill_blocks(3u);
  focus_metric_compute(s_st_img, ST_W, ST_H, &full, true, &r_sharp);
  if (r_sharp.tenengrad_sum <= 0xFFFFFFFFULL)
  {
    return 0;
  }
  if (!st_close(r_sharp.tenengrad,
                (double)r_sharp.tenengrad_sum / (double)r_sharp.grad_pixels, 1e-12))
  {
    return 0;
  }
  if (r_sharp.laplacian_sq_sum <= 0xFFFFFFFFULL)
  {
    return 0;
  }

  /* 7. Score selector. */
  if (focus_metric_score(&r_sharp, FOCUS_METRIC_TENENGRAD) != r_sharp.tenengrad)
  {
    return 0;
  }
  if (focus_metric_score(&r_sharp, FOCUS_METRIC_LAPLACIAN) != r_sharp.laplacian_variance)
  {
    return 0;
  }

  return 1;
}
