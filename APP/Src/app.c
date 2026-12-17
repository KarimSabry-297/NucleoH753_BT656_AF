/**
 * @file    app.c
 * @ingroup app
 * @brief   APP: NUCLEO-H753ZI BT.656 focus/autofocus application.
 */
#include "app_internal.h"
#include "bsp_led.h"
#include "bt656_luma.h"
#include "cli.h"
#include "mcal_time.h"
#include "mcal_uart.h"
#include "stm32h7xx_hal.h"
#include "telemetry.h"
#include <math.h>
#include <string.h>

app_ctx_t g_app;

static double app_sim_score(void);
static int app_sweep_move(void *ctx, int32_t position);
static int app_sweep_measure(void *ctx, double *score);
static uint32_t app_sweep_now(void *ctx);
static void af_on_point(void *ctx, const focus_sweep_point_t *point);
static void af_on_done(void *ctx, const focus_sweep_summary_t *summary);
static void af_on_error(void *ctx, int32_t code);
static void app_led_update(void);

/* ------------------------------------------------------------------------- */
/* Settings                                                                   */
/* ------------------------------------------------------------------------- */

void app_settings_defaults(app_settings_t *set)
{
  memset(set, 0, sizeof(*set));
  set->metric = FOCUS_METRIC_TENENGRAD;
  set->compute_laplacian = true;
  set->roi_auto = true;
  set->roi_percent = FOCUS_ROI_CENTER_PERCENT;

  set->scan_min = AF_DEFAULT_SCAN_MIN;
  set->scan_max = AF_DEFAULT_SCAN_MAX;
  set->coarse_step = AF_DEFAULT_COARSE_STEP;
  set->fine_step = AF_DEFAULT_FINE_STEP;
  set->settle_ms = AF_DEFAULT_SETTLE_MS;
  set->avg_frames = AF_DEFAULT_AVG_FRAMES;
  set->retries = AF_MEASURE_RETRIES;

  set->stream = false;
  set->stream_period_ms = TELEMETRY_STREAM_PERIOD_MS;

  set->source = APP_SOURCE_CAMERA;
  set->sim_focus_pos = AF_SIM_DEFAULT_FOCUS_POS;
  set->sim_noise_pct = AF_SIM_DEFAULT_NOISE_PCT;
}

int app_validate_settings(const app_settings_t *set)
{
  int64_t range;
  int64_t coarse_count;
  int64_t worst_fine;
  focus_roi_t roi;

  if (set == NULL)
  {
    return -1;
  }
  if ((set->scan_min > set->scan_max) ||
      (set->coarse_step < 1) || (set->fine_step < 1) ||
      (set->fine_step > set->coarse_step) ||
      (set->avg_frames < 1u) || (set->avg_frames > 32u) ||
      (set->settle_ms > 60000u) ||
      (set->stream_period_ms < 20u) || (set->stream_period_ms > 60000u) ||
      (set->sim_noise_pct < 0.0) || (set->sim_noise_pct > 100.0))
  {
    return -1;
  }

  range = (int64_t)set->scan_max - (int64_t)set->scan_min;
  coarse_count = (range / set->coarse_step) + 1;
  if ((coarse_count < 1) || (coarse_count > (int64_t)FOCUS_SWEEP_MAX_POINTS))
  {
    return -1;
  }
  worst_fine = ((2 * (int64_t)set->coarse_step) / (int64_t)set->fine_step) + 1;
  if (worst_fine > (int64_t)FOCUS_SWEEP_MAX_POINTS)
  {
    return -1;
  }

  if (set->roi_auto)
  {
    if ((set->roi_percent < 1u) || (set->roi_percent > 100u))
    {
      return -1;
    }
    focus_roi_center(BT656_FIELD_WIDTH, BT656_FIELD_HEIGHT,
                     set->roi_percent, &roi);
  }
  else
  {
    roi = set->roi;
  }
  if ((roi.w == 0u) || (roi.h == 0u) ||
      (roi.x >= BT656_FIELD_WIDTH) || (roi.y >= BT656_FIELD_HEIGHT) ||
      (((uint32_t)roi.x + roi.w) > BT656_FIELD_WIDTH) ||
      (((uint32_t)roi.y + roi.h) > BT656_FIELD_HEIGHT))
  {
    return -1;
  }
  return 0;
}

void app_update_roi(void)
{
  if (g_app.set.roi_auto)
  {
    focus_roi_center(BT656_FIELD_WIDTH, BT656_FIELD_HEIGHT,
                     g_app.set.roi_percent, &g_app.set.roi);
  }
}

int app_rebuild_sweep(void)
{
  focus_sweep_config_t cfg;
  focus_sweep_io_t io;
  focus_sweep_events_t events;

  cfg.min_pos = g_app.set.scan_min;
  cfg.max_pos = g_app.set.scan_max;
  cfg.coarse_step = g_app.set.coarse_step;
  cfg.fine_step = g_app.set.fine_step;
  cfg.settle_ms = g_app.set.settle_ms;
  cfg.avg_frames = g_app.set.avg_frames;
  cfg.max_retries = g_app.set.retries;

  io.move_to = app_sweep_move;
  io.measure = app_sweep_measure;
  io.now_ms = app_sweep_now;
  io.ctx = NULL;

  events.on_point = af_on_point;
  events.on_done = af_on_done;
  events.on_error = af_on_error;

  return focus_sweep_init(&g_app.sweep, &cfg, &io, &events, NULL);
}

int app_apply_settings(const app_settings_t *set)
{
  app_settings_t previous;

  if (app_validate_settings(set) != 0)
  {
    return -1;
  }
  if (focus_sweep_active(&g_app.sweep))
  {
    return -3;
  }

  previous = g_app.set;
  g_app.set = *set;
  app_update_roi();

  if (app_rebuild_sweep() != 0)
  {
    g_app.set = previous;
    app_update_roi();
    (void)app_rebuild_sweep();
    return -2;
  }
  return 0;
}

/* ------------------------------------------------------------------------- */
/* Measurement                                                                */
/* ------------------------------------------------------------------------- */

static double app_sim_score(void)
{
  double d = (double)motor_position(&g_app.motor) -
             (double)g_app.set.sim_focus_pos;
  double base = 100000.0 / (1.0 + ((d * d) /
                    (AF_SIM_PEAK_WIDTH * AF_SIM_PEAK_WIDTH)));
  double noise = 0.0;
  double value;

  g_app.sim_rng = (g_app.sim_rng * 1664525u) + 1013904223u;
  noise = (((double)(g_app.sim_rng % 2001u) / 1000.0) - 1.0) *
          (g_app.set.sim_noise_pct / 100.0);
  value = base * (1.0 + noise);
  return (value > 0.0) ? value : 0.0;
}

int app_measure_result(focus_capture_result_t *result, double *score)
{
  int rc;

  if ((result == NULL) || (score == NULL))
  {
    return -1;
  }

  if (g_app.set.source == APP_SOURCE_SIM)
  {
    double value = app_sim_score();
    memset(result, 0, sizeof(*result));
    result->metric.tenengrad = value;
    result->metric.laplacian_variance =
      (g_app.set.metric == FOCUS_METRIC_LAPLACIAN) ? value : 0.0;
    result->metric.mean_luma = 128.0;
    result->metric.std_luma = 80.0;
    result->metric.roi_pixels = (uint32_t)g_app.set.roi.w * g_app.set.roi.h;
    result->sequence = ++g_app.sim_seq;
    result->capture_us = 0u;
    result->metric_us = 0u;
    *score = value;
    g_app.frames_measured++;
    return 0;
  }

  if (!g_app.capture_ready)
  {
    return -1;
  }

  rc = focus_capture_measure(&g_app.set.roi, g_app.set.compute_laplacian,
                             result);
  if (rc != 0)
  {
    app_note_error(rc);
    return rc;
  }

  g_app.last_capture = *result;
  g_app.have_last_capture = true;
  g_app.frames_measured++;
  *score = focus_metric_score(&result->metric, g_app.set.metric);
  return 0;
}

int app_measure_score(double *score)
{
  focus_capture_result_t result;
  return app_measure_result(&result, score);
}

void app_note_error(int32_t code)
{
  g_app.last_error_code = code;
  g_app.last_error_ms = mcal_time_now_ms();
}

/* ------------------------------------------------------------------------- */
/* Telemetry                                                                  */
/* ------------------------------------------------------------------------- */

const char *app_source_name(app_source_t source)
{
  return (source == APP_SOURCE_SIM) ? "sim" : "camera";
}

void app_print_frame(const focus_capture_result_t *result, double score)
{
  telemetry_line_t line;

  if (result == NULL)
  {
    return;
  }

  tel_begin(&line);
  tel_str(&line, "FRAME,");
  tel_u32(&line, result->sequence);
  tel_char(&line, ',');
  tel_u32(&line, mcal_time_now_ms());
  tel_char(&line, ',');
  tel_str(&line, app_source_name(g_app.set.source));
  tel_char(&line, ',');
  tel_i32(&line, motor_position(&g_app.motor));
  tel_char(&line, ',');
  tel_str(&line, focus_metric_kind_name(g_app.set.metric));
  tel_char(&line, ',');
  tel_fixed(&line, score, 3u);
  tel_char(&line, ',');
  tel_fixed(&line, result->metric.tenengrad, 3u);
  tel_char(&line, ',');
  tel_fixed(&line, result->metric.sobel_rms, 3u);
  tel_char(&line, ',');
  tel_fixed(&line, result->metric.laplacian_variance, 3u);
  tel_char(&line, ',');
  tel_fixed(&line, result->metric.mean_luma, 2u);
  tel_char(&line, ',');
  tel_fixed(&line, result->metric.std_luma, 2u);
  tel_char(&line, ',');
  tel_u32(&line, result->metric.grad_pixels);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.x);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.y);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.w);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.h);
  tel_char(&line, ',');
  tel_u32(&line, result->capture_us);
  tel_char(&line, ',');
  tel_u32(&line, result->metric_us);
  tel_send(&line);
}

void app_print_status(void)
{
  telemetry_line_t line;
  focus_capture_stats_t stats;

  focus_capture_get_stats(&stats);

  tel_begin(&line);
  tel_str(&line, "STATUS fw=");
  tel_str(&line, APP_FW_VERSION);
  tel_str(&line, " board=" BOARD_NAME);
  tel_str(&line, " sysclk=");
  tel_u32(&line, SystemCoreClock);
  tel_str(&line, " hclk=");
  tel_u32(&line, HAL_RCC_GetHCLKFreq());
  tel_str(&line, " pclk1=");
  tel_u32(&line, HAL_RCC_GetPCLK1Freq());
  tel_send(&line);

  tel_begin(&line);
  tel_str(&line, "STATUS metric=");
  tel_str(&line, focus_metric_kind_name(g_app.set.metric));
  tel_str(&line, " lap=");
  tel_str(&line, g_app.set.compute_laplacian ? "on" : "off");
  tel_str(&line, " roi=");
  tel_u32(&line, g_app.set.roi.x);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.y);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.w);
  tel_char(&line, ',');
  tel_u32(&line, g_app.set.roi.h);
  tel_str(&line, " source=");
  tel_str(&line, app_source_name(g_app.set.source));
  tel_str(&line, " stream=");
  tel_str(&line, g_app.set.stream ? "on" : "off");
  tel_str(&line, " period=");
  tel_u32(&line, g_app.set.stream_period_ms);
  tel_str(&line, "ms");
  tel_send(&line);

  tel_begin(&line);
  tel_str(&line, "STATUS motor=");
  tel_str(&line, (g_app.motor.ops != NULL) ? g_app.motor.ops->name : "none");
  tel_str(&line, " pos=");
  tel_i32(&line, motor_position(&g_app.motor));
  tel_str(&line, " range=");
  tel_i32(&line, g_app.set.scan_min);
  tel_char(&line, '.');
  tel_char(&line, '.');
  tel_i32(&line, g_app.set.scan_max);
  tel_str(&line, " coarse=");
  tel_i32(&line, g_app.set.coarse_step);
  tel_str(&line, " fine=");
  tel_i32(&line, g_app.set.fine_step);
  tel_str(&line, " settle=");
  tel_u32(&line, g_app.set.settle_ms);
  tel_str(&line, "ms avg=");
  tel_u32(&line, g_app.set.avg_frames);
  tel_send(&line);

  tel_begin(&line);
  tel_str(&line, "STATUS sweep=");
  tel_str(&line, focus_sweep_state_name(focus_sweep_state(&g_app.sweep)));
  tel_str(&line, " phase=");
  tel_str(&line, focus_sweep_phase_name(focus_sweep_phase(&g_app.sweep)));
  tel_str(&line, " point=");
  tel_u32(&line, g_app.sweep.index + 1u);
  tel_char(&line, '/');
  tel_u32(&line, g_app.sweep.point_count);
  tel_str(&line, " af_runs=");
  tel_u32(&line, g_app.af_runs);
  if (g_app.af_have_result)
  {
    tel_str(&line, " last_af=");
    tel_i32(&line, g_app.af_best_pos);
    tel_char(&line, '/');
    tel_fixed(&line, g_app.af_best_score, 3u);
  }
  tel_send(&line);

  tel_begin(&line);
  tel_str(&line, "STATUS frames=");
  tel_u32(&line, g_app.frames_measured);
  tel_str(&line, " cap_ok=");
  tel_u32(&line, stats.frames_ok);
  tel_str(&line, " timeouts=");
  tel_u32(&line, stats.timeouts);
  tel_str(&line, " errors=");
  tel_u32(&line, stats.errors);
  tel_str(&line, " last_err=");
  tel_i32(&line, g_app.last_error_code);
  tel_str(&line, " uart_ovr=");
  tel_u32(&line, mcal_uart_rx_overruns());
  tel_str(&line, " uart_err=");
  tel_u32(&line, mcal_uart_rx_errors());
  tel_str(&line, " uptime=");
  tel_u32(&line, (uint32_t)(mcal_time_now_ms() - g_app.boot_ms));
  tel_str(&line, "ms");
  tel_send(&line);
}

/* ------------------------------------------------------------------------- */
/* Sweep glue                                                                 */
/* ------------------------------------------------------------------------- */

static int app_sweep_move(void *ctx, int32_t position)
{
  (void)ctx;
  return motor_move_to(&g_app.motor, position);
}

static int app_sweep_measure(void *ctx, double *score)
{
  (void)ctx;
  return app_measure_score(score);
}

static uint32_t app_sweep_now(void *ctx)
{
  (void)ctx;
  return mcal_time_now_ms();
}

static void af_on_point(void *ctx, const focus_sweep_point_t *point)
{
  telemetry_line_t line;

  (void)ctx;
  if (point == NULL)
  {
    return;
  }
  tel_begin(&line);
  tel_str(&line, "AF,PT,");
  tel_str(&line, point->fine ? "fine" : "coarse");
  tel_char(&line, ',');
  tel_u32(&line, point->index);
  tel_char(&line, '/');
  tel_u32(&line, point->total);
  tel_char(&line, ',');
  tel_i32(&line, point->position);
  tel_char(&line, ',');
  tel_fixed(&line, point->score, 3u);
  tel_send(&line);
}

static void af_on_done(void *ctx, const focus_sweep_summary_t *summary)
{
  telemetry_line_t line;

  (void)ctx;
  if (summary == NULL)
  {
    return;
  }
  g_app.af_have_result = true;
  g_app.af_best_pos = summary->best_position;
  g_app.af_best_score = summary->best_score;
  g_app.af_best_ms = mcal_time_now_ms();
  bsp_led_set(BSP_LED_BLUE, false);

  tel_begin(&line);
  tel_str(&line, "AF,DONE,");
  tel_i32(&line, summary->best_position);
  tel_char(&line, ',');
  tel_fixed(&line, summary->best_score, 3u);
  tel_char(&line, ',');
  tel_i32(&line, summary->coarse_best_position);
  tel_char(&line, ',');
  tel_fixed(&line, summary->coarse_best_score, 3u);
  tel_char(&line, ',');
  tel_u32(&line, summary->coarse_points);
  tel_char(&line, ',');
  tel_u32(&line, summary->fine_points);
  tel_char(&line, ',');
  tel_u32(&line, summary->elapsed_ms);
  tel_send(&line);
}

static void af_on_error(void *ctx, int32_t code)
{
  telemetry_line_t line;

  (void)ctx;
  app_note_error(code);
  bsp_led_set(BSP_LED_BLUE, false);

  tel_begin(&line);
  tel_str(&line, "AF,ERR,");
  tel_i32(&line, code);
  tel_send(&line);
}

/* ------------------------------------------------------------------------- */
/* LEDs / main loop                                                           */
/* ------------------------------------------------------------------------- */

static void app_led_update(void)
{
  uint32_t now = mcal_time_now_ms();

  if ((uint32_t)(now - g_app.led_green_ms) >= 500u)
  {
    bsp_led_toggle(BSP_LED_GREEN);
    g_app.led_green_ms = now;
  }
  bsp_led_set(BSP_LED_BLUE, focus_sweep_active(&g_app.sweep));
  bsp_led_set(BSP_LED_RED,
              (uint32_t)(now - g_app.last_error_ms) < 1000u);
}

/* ------------------------------------------------------------------------- */
/* Init / run                                                                 */
/* ------------------------------------------------------------------------- */

static void app_banner(void)
{
  telemetry_line_t line;

  tel_text("");
  tel_text("NUCLEO-H753ZI BT.656 focus / autofocus firmware");
  tel_begin(&line);
  tel_str(&line, "VERSION fw=" APP_FW_VERSION " built=" __DATE__ " " __TIME__);
  tel_send(&line);
  tel_begin(&line);
  tel_str(&line, "CLOCK sysclk=");
  tel_u32(&line, SystemCoreClock);
  tel_str(&line, " hclk=");
  tel_u32(&line, HAL_RCC_GetHCLKFreq());
  tel_str(&line, " pclk1=");
  tel_u32(&line, HAL_RCC_GetPCLK1Freq());
  tel_send(&line);
  tel_begin(&line);
  tel_str(&line, "CAPTURE PAL 625/50 field ");
  tel_u32(&line, BT656_FIELD_WIDTH);
  tel_char(&line, 'x');
  tel_u32(&line, BT656_FIELD_HEIGHT);
  tel_str(&line, " raw=");
  tel_u32(&line, BT656_RAW_BYTES);
  tel_str(&line, "B");
  tel_send(&line);
  tel_text("Type 'help' for commands. Default source is camera; use");
  tel_text("'source sim' to exercise the full autofocus sweep without hardware.");
}

int app_init(void)
{
  app_settings_t defaults;

  memset(&g_app, 0, sizeof(g_app));
  app_settings_defaults(&defaults);
  g_app.set = defaults;
  g_app.sim_rng = 0x12345678u;
  g_app.boot_ms = mcal_time_now_ms();
  g_app.led_green_ms = g_app.boot_ms;
  g_app.last_error_ms = g_app.boot_ms - 5000u;

  bsp_led_init();

  if (mcal_uart_init(VCP_UART_BAUD) != 0)
  {
    bsp_led_set(BSP_LED_RED, true);
    while (1)
    {
    }
  }

  app_banner();

  if (motor_init(&g_app.motor, &motor_sim_ops, &g_app.motor_sim,
                 AF_DEFAULT_SCAN_MIN, AF_DEFAULT_SCAN_MAX) != 0)
  {
    tel_text("ERR motor init failed");
  }

  app_update_roi();

  if (focus_capture_init() == 0)
  {
    g_app.capture_ready = true;
  }
  else
  {
    g_app.capture_ready = false;
    app_note_error(-1);
    tel_text("ERR DCMI capture init failed (CLI and sim source still work)");
  }

  if (app_rebuild_sweep() != 0)
  {
    tel_text("ERR focus sweep init failed");
  }

  app_cli_init();

  {
    telemetry_line_t line;
    int luma_ok = bt656_luma_selftest();
    int metric_ok = focus_metric_selftest();
    int sweep_ok = focus_sweep_selftest();
    tel_begin(&line);
    tel_str(&line, "SELFTEST luma=");
    tel_str(&line, luma_ok ? "pass" : "FAIL");
    tel_str(&line, " metric=");
    tel_str(&line, metric_ok ? "pass" : "FAIL");
    tel_str(&line, " sweep=");
    tel_str(&line, sweep_ok ? "pass" : "FAIL");
    tel_send(&line);
  }

  bsp_led_set(BSP_LED_GREEN, true);
  bsp_led_set(BSP_LED_BLUE, false);
  bsp_led_set(BSP_LED_RED, false);
  return 0;
}

void app_run(void)
{
  for (;;)
  {
    cli_poll();

    if (focus_sweep_active(&g_app.sweep))
    {
      focus_sweep_step(&g_app.sweep);
    }

    if (g_app.set.stream &&
        ((int32_t)(mcal_time_now_ms() - g_app.stream_next_ms) >= 0))
    {
      focus_capture_result_t result;
      double score = 0.0;
      int rc = app_measure_result(&result, &score);

      if (rc == 0)
      {
        app_print_frame(&result, score);
      }
      else
      {
        telemetry_line_t line;
        app_note_error(rc);
        tel_begin(&line);
        tel_str(&line, "ERR capture rc=");
        tel_i32(&line, rc);
        tel_send(&line);
      }
      g_app.stream_next_ms = mcal_time_now_ms() + g_app.set.stream_period_ms;
    }

    app_led_update();
    __WFI();
  }
}
