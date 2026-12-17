/**
 * @file    test_services.c
 * @brief   Host-side tests for the hardware-independent services.
 *
 * Build and run with Tests/host/run_host_tests.bat (uses the MSVC toolchain
 * installed with Visual Studio). The same code also runs on the target through
 * the 'test' CLI command, via the built-in self-tests.
 */
#include <stdio.h>
#include <string.h>

#include "bt656_luma.h"
#include "focus_metric.h"
#include "focus_sweep.h"

static int s_failures;

#define CHECK(cond) do {                                                    \
  if (!(cond)) {                                                            \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                  \
    s_failures++;                                                           \
  }                                                                         \
} while (0)

static void test_selectors_and_roi(void)
{
  focus_roi_t roi;

  focus_roi_center(720u, 288u, 50u, &roi);
  CHECK(roi.x == 180u);
  CHECK(roi.y == 72u);
  CHECK(roi.w == 360u);
  CHECK(roi.h == 144u);
  CHECK(focus_roi_valid(&roi, 720u, 288u));

  roi.x = 700u;
  roi.w = 100u;
  CHECK(focus_roi_valid(&roi, 720u, 288u));   /* partially inside is valid */

  roi.x = 800u;
  CHECK(!focus_roi_valid(&roi, 720u, 288u));  /* fully outside */
}

static void test_metric_blur_monotonic(void)
{
  static uint8_t luma[720u * 288u];
  focus_roi_t roi;
  double previous = 1.0e30;
  uint16_t period;

  focus_roi_full(720u, 288u, &roi);

  /* Square-wave stripes with growing period: fewer edges -> lower score. */
  for (period = 2u; period <= 32u; period = (uint16_t)(period * 2u))
  {
    focus_metric_result_t result;
    uint16_t x;
    uint16_t y;

    for (y = 0u; y < 288u; y++)
    {
      for (x = 0u; x < 720u; x++)
      {
        luma[(y * 720u) + x] = ((x / period) & 1u) ? 255u : 0u;
      }
    }

    focus_metric_compute(luma, 720u, 288u, &roi, true, &result);
    CHECK(result.tenengrad > 0.0);
    CHECK(result.sobel_rms > 0.0);
    CHECK(result.tenengrad < previous);
    CHECK(result.grad_pixels > 0u);
    previous = result.tenengrad;
  }
}

static void test_flat_image(void)
{
  static uint8_t luma[720u * 288u];
  focus_roi_t roi;
  focus_metric_result_t result;

  memset(luma, 128, sizeof(luma));
  focus_roi_full(720u, 288u, &roi);
  focus_metric_compute(luma, 720u, 288u, &roi, true, &result);

  CHECK(result.tenengrad == 0.0);
  CHECK(result.laplacian_variance == 0.0);
  CHECK(result.mean_luma > 127.9);
  CHECK(result.mean_luma < 128.1);
  CHECK(result.std_luma < 0.001);
}

static void test_pgm_header(void)
{
  char header[32];
  uint32_t n;

  n = bt656_format_pgm_header(header, sizeof(header), 720u, 288u);
  CHECK(n == 15u);
  CHECK(strcmp(header, "P5\n720 288\n255\n") == 0);
}

static void test_luma_roundtrip(void)
{
  static uint8_t luma_in[720u * 288u];
  static uint8_t raw[720u * 288u * 2u];
  static uint8_t luma_out[720u * 288u];
  uint32_t i;
  int mismatches = 0;

  for (i = 0u; i < sizeof(luma_in); i++)
  {
    luma_in[i] = (uint8_t)(i * 37u);
  }
  bt656_build_synthetic_field(luma_in, raw, 720u, 288u);
  bt656_extract_luma_field(raw, luma_out, 720u, 288u);

  for (i = 0u; i < sizeof(luma_in); i++)
  {
    if (luma_in[i] != luma_out[i])
    {
      mismatches++;
    }
  }
  CHECK(mismatches == 0);
}

static void test_sweep_config_limits(void)
{
  focus_sweep_t sweep;
  focus_sweep_config_t cfg;
  focus_sweep_io_t io;

  memset(&cfg, 0, sizeof(cfg));
  memset(&io, 0, sizeof(io));

  cfg.min_pos = 0;
  cfg.max_pos = 1000;
  cfg.coarse_step = 1;      /* 1001 points: too many */
  cfg.fine_step = 1;
  cfg.avg_frames = 1u;
  io.move_to = NULL;
  io.measure = NULL;
  io.now_ms = NULL;

  /* Init must reject NULL IO first. */
  CHECK(focus_sweep_init(&sweep, &cfg, &io, NULL, NULL) ==
        FOCUS_SWEEP_ERR_CONFIG);
}

int main(void)
{
  int luma_ok;
  int metric_ok;
  int sweep_ok;

  luma_ok = bt656_luma_selftest();
  metric_ok = focus_metric_selftest();
  sweep_ok = focus_sweep_selftest();

  printf("built-in self-tests: luma=%s metric=%s sweep=%s\n",
         luma_ok ? "pass" : "FAIL",
         metric_ok ? "pass" : "FAIL",
         sweep_ok ? "pass" : "FAIL");

  CHECK(luma_ok == 1);
  CHECK(metric_ok == 1);
  CHECK(sweep_ok == 1);

  test_selectors_and_roi();
  test_metric_blur_monotonic();
  test_flat_image();
  test_pgm_header();
  test_luma_roundtrip();
  test_sweep_config_limits();

  if (s_failures == 0)
  {
    printf("ALL HOST TESTS PASSED\n");
    return 0;
  }
  printf("%d HOST TEST(S) FAILED\n", s_failures);
  return 1;
}
