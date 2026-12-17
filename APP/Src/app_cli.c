/**
 * @file    app_cli.c
 * @ingroup app
 * @brief   APP: command handlers for the UART console.
 *
 * The parser itself lives in Services/cli.c; this file maps commands onto the
 * application settings, capture path, motor and autofocus sweep.
 */
#include "app_internal.h"
#include "bsp_led.h"
#include "bt656_luma.h"
#include "cli.h"
#include "focus_capture.h"
#include "mcal_time.h"
#include "telemetry.h"
#include <string.h>

/* ------------------------------------------------------------------------- */
/* Helpers                                                                    */
/* ------------------------------------------------------------------------- */

static void print_usage(const char *usage)
{
  telemetry_line_t line;

  tel_begin(&line);
  tel_str(&line, "USAGE ");
  tel_str(&line, usage);
  tel_send(&line);
}

static int parse_u32_range(const char *text, uint32_t lo, uint32_t hi,
                           uint32_t *out)
{
  int32_t value;

  if ((out == NULL) || (cli_parse_i32(text, &value) != 0))
  {
    return -1;
  }
  if ((value < 0) || ((uint32_t)value < lo) || ((uint32_t)value > hi))
  {
    return -1;
  }
  *out = (uint32_t)value;
  return 0;
}

static int commit_settings(const app_settings_t *next, const char *what)
{
  int rc = app_apply_settings(next);

  if (rc == 0)
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "OK ");
    tel_str(&line, what);
    tel_send(&line);
    return 0;
  }
  if (rc == -3)
  {
    tel_text("ERR autofocus running, send 'af stop' first");
  }
  else
  {
    tel_text("ERR invalid settings (range/step/ROI), see help");
  }
  return 1;
}

static bool af_busy(void)
{
  if (focus_sweep_active(&g_app.sweep))
  {
    tel_text("ERR autofocus running, send 'af stop' first");
    return true;
  }
  return false;
}

/* ------------------------------------------------------------------------- */
/* Informational commands                                                     */
/* ------------------------------------------------------------------------- */

static int cmd_status(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  app_print_status();

  if (g_app.have_last_capture)
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "LAST seq=");
    tel_u32(&line, g_app.last_capture.sequence);
    tel_str(&line, " ten=");
    tel_fixed(&line, g_app.last_capture.metric.tenengrad, 3u);
    tel_str(&line, " lap=");
    tel_fixed(&line, g_app.last_capture.metric.laplacian_variance, 3u);
    tel_str(&line, " mean=");
    tel_fixed(&line, g_app.last_capture.metric.mean_luma, 2u);
    tel_str(&line, " std=");
    tel_fixed(&line, g_app.last_capture.metric.std_luma, 2u);
    tel_send(&line);
  }
  return 0;
}

static int cmd_version(int argc, char **argv)
{
  telemetry_line_t line;

  (void)argc;
  (void)argv;
  tel_begin(&line);
  tel_str(&line, "VERSION fw=" APP_FW_VERSION " built=" __DATE__ " " __TIME__);
  tel_str(&line, " gcc=" __VERSION__);
  tel_send(&line);
  return 0;
}

static int cmd_cap(int argc, char **argv)
{
  uint32_t count = 1u;
  uint32_t i;

  if ((argc > 2) || ((argc == 2) &&
      (parse_u32_range(argv[1], 1u, 20u, &count) != 0)))
  {
    print_usage("cap [1..20]");
    return 1;
  }
  if (af_busy())
  {
    return 1;
  }

  for (i = 0u; i < count; i++)
  {
    focus_capture_result_t result;
    double score = 0.0;
    int rc = app_measure_result(&result, &score);

    if (rc != 0)
    {
      telemetry_line_t line;
      tel_begin(&line);
      tel_str(&line, "ERR capture failed rc=");
      tel_i32(&line, rc);
      tel_send(&line);
      return 1;
    }
    app_print_frame(&result, score);
  }
  return 0;
}

static int cmd_dump(int argc, char **argv)
{
  focus_capture_result_t result;
  double score = 0.0;
  char header[32];
  uint32_t header_len;
  uint16_t width;
  uint16_t height;
  int rc;

  (void)argc;
  (void)argv;

  if (g_app.set.source != APP_SOURCE_CAMERA)
  {
    tel_text("ERR dump needs a real capture, use 'source camera'");
    return 1;
  }
  if (!g_app.capture_ready)
  {
    tel_text("ERR DCMI not initialised");
    return 1;
  }
  if (af_busy())
  {
    return 1;
  }
  if (g_app.set.stream)
  {
    tel_text("ERR turn streaming off before 'dump'");
    return 1;
  }

  rc = app_measure_result(&result, &score);
  if (rc != 0)
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "ERR capture failed rc=");
    tel_i32(&line, rc);
    tel_send(&line);
    return 1;
  }

  width = focus_capture_width();
  height = focus_capture_height();
  header_len = bt656_format_pgm_header(header, sizeof(header), width, height);
  if (header_len == 0u)
  {
    tel_text("ERR PGM header");
    return 1;
  }

  /* Binary PGM: header then raw luma. No text between them. */
  tel_raw((const uint8_t *)header, header_len);
  tel_raw(focus_capture_luma(), (size_t)width * (size_t)height);
  tel_text("DUMP,DONE");
  return 0;
}

static int cmd_test(int argc, char **argv)
{
  telemetry_line_t line;
  int luma_ok;
  int metric_ok;
  int sweep_ok;

  (void)argc;
  (void)argv;

  luma_ok = bt656_luma_selftest();
  metric_ok = focus_metric_selftest();
  sweep_ok = focus_sweep_selftest();

  tel_begin(&line);
  tel_str(&line, "TEST luma=");
  tel_str(&line, luma_ok ? "pass" : "FAIL");
  tel_str(&line, " metric=");
  tel_str(&line, metric_ok ? "pass" : "FAIL");
  tel_str(&line, " sweep=");
  tel_str(&line, sweep_ok ? "pass" : "FAIL");
  tel_send(&line);
  return (luma_ok && metric_ok && sweep_ok) ? 0 : 1;
}

/* ------------------------------------------------------------------------- */
/* Measurement settings                                                       */
/* ------------------------------------------------------------------------- */

static int cmd_metric(int argc, char **argv)
{
  focus_metric_kind_t kind;

  if (argc != 2)
  {
    print_usage("metric tenengrad|laplacian");
    return 1;
  }
  if ((strcmp(argv[1], "tenengrad") == 0) || (strcmp(argv[1], "ten") == 0))
  {
    kind = FOCUS_METRIC_TENENGRAD;
  }
  else if ((strcmp(argv[1], "laplacian") == 0) ||
           (strcmp(argv[1], "lap") == 0))
  {
    kind = FOCUS_METRIC_LAPLACIAN;
  }
  else
  {
    print_usage("metric tenengrad|laplacian");
    return 1;
  }
  g_app.set.metric = kind;
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "OK metric=");
    tel_str(&line, focus_metric_kind_name(kind));
    tel_send(&line);
  }
  return 0;
}

static int cmd_lap(int argc, char **argv)
{
  bool on;

  if ((argc != 2) || (cli_parse_bool(argv[1], &on) != 0))
  {
    print_usage("lap on|off");
    return 1;
  }
  g_app.set.compute_laplacian = on;
  tel_text(on ? "OK lap=on" : "OK lap=off");
  return 0;
}

static int cmd_roi(int argc, char **argv)
{
  app_settings_t next = g_app.set;

  if (argc < 2)
  {
    print_usage("roi auto [pct] | roi full | roi <x> <y> <w> <h>");
    return 1;
  }

  if (strcmp(argv[1], "auto") == 0)
  {
    uint32_t percent = next.roi_percent;
    if ((argc == 3) && (parse_u32_range(argv[2], 1u, 100u, &percent) != 0))
    {
      print_usage("roi auto [1..100]");
      return 1;
    }
    if (argc > 3)
    {
      print_usage("roi auto [1..100]");
      return 1;
    }
    next.roi_auto = true;
    next.roi_percent = (uint8_t)percent;
  }
  else if (strcmp(argv[1], "full") == 0)
  {
    if (argc != 2)
    {
      print_usage("roi full");
      return 1;
    }
    next.roi_auto = true;
    next.roi_percent = 100u;
  }
  else
  {
    int32_t x;
    int32_t y;
    int32_t w;
    int32_t h;

    if (argc != 6)
    {
      print_usage("roi <x> <y> <w> <h>");
      return 1;
    }
    if ((cli_parse_i32(argv[1], &x) != 0) ||
        (cli_parse_i32(argv[2], &y) != 0) ||
        (cli_parse_i32(argv[3], &w) != 0) ||
        (cli_parse_i32(argv[4], &h) != 0))
    {
      print_usage("roi <x> <y> <w> <h>");
      return 1;
    }
    if ((x < 0) || (y < 0) || (w < 1) || (h < 1) ||
        (w > (int32_t)BT656_FIELD_WIDTH) || (h > (int32_t)BT656_FIELD_HEIGHT))
    {
      tel_text("ERR ROI out of range");
      return 1;
    }
    next.roi_auto = false;
    next.roi.x = (uint16_t)x;
    next.roi.y = (uint16_t)y;
    next.roi.w = (uint16_t)w;
    next.roi.h = (uint16_t)h;
  }

  if (commit_settings(&next, "roi") != 0)
  {
    return 1;
  }
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "ROI ");
    tel_u32(&line, g_app.set.roi.x);
    tel_char(&line, ',');
    tel_u32(&line, g_app.set.roi.y);
    tel_char(&line, ',');
    tel_u32(&line, g_app.set.roi.w);
    tel_char(&line, ',');
    tel_u32(&line, g_app.set.roi.h);
    tel_send(&line);
  }
  return 0;
}

static int cmd_scan(int argc, char **argv)
{
  app_settings_t next = g_app.set;
  int32_t lo;
  int32_t hi;

  if (argc != 3)
  {
    print_usage("scan <min> <max>");
    return 1;
  }
  if ((cli_parse_i32(argv[1], &lo) != 0) || (cli_parse_i32(argv[2], &hi) != 0))
  {
    print_usage("scan <min> <max>");
    return 1;
  }
  next.scan_min = lo;
  next.scan_max = hi;
  if (commit_settings(&next, "scan") != 0)
  {
    return 1;
  }
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "SCAN ");
    tel_i32(&line, lo);
    tel_char(&line, '.');
    tel_char(&line, '.');
    tel_i32(&line, hi);
    tel_send(&line);
  }
  return 0;
}

static int cmd_steps(int argc, char **argv)
{
  app_settings_t next = g_app.set;
  int32_t coarse;
  int32_t fine;

  if (argc != 3)
  {
    print_usage("steps <coarse> <fine>");
    return 1;
  }
  if ((cli_parse_i32(argv[1], &coarse) != 0) ||
      (cli_parse_i32(argv[2], &fine) != 0))
  {
    print_usage("steps <coarse> <fine>");
    return 1;
  }
  next.coarse_step = coarse;
  next.fine_step = fine;
  return commit_settings(&next, "steps");
}

static int cmd_settle(int argc, char **argv)
{
  app_settings_t next = g_app.set;
  uint32_t ms;

  if ((argc != 2) || (parse_u32_range(argv[1], 0u, 60000u, &ms) != 0))
  {
    print_usage("settle <0..60000 ms>");
    return 1;
  }
  next.settle_ms = ms;
  return commit_settings(&next, "settle");
}

static int cmd_avg(int argc, char **argv)
{
  app_settings_t next = g_app.set;
  uint32_t frames;

  if ((argc != 2) || (parse_u32_range(argv[1], 1u, 32u, &frames) != 0))
  {
    print_usage("avg <1..32>");
    return 1;
  }
  next.avg_frames = (uint16_t)frames;
  return commit_settings(&next, "avg");
}

static int cmd_retries(int argc, char **argv)
{
  app_settings_t next = g_app.set;
  uint32_t retries;

  if ((argc != 2) || (parse_u32_range(argv[1], 0u, 10u, &retries) != 0))
  {
    print_usage("retries <0..10>");
    return 1;
  }
  next.retries = (uint8_t)retries;
  return commit_settings(&next, "retries");
}

/* ------------------------------------------------------------------------- */
/* Motor / autofocus                                                          */
/* ------------------------------------------------------------------------- */

static int cmd_motor(int argc, char **argv)
{
  int32_t position;
  int rc;

  if ((argc != 2) || (cli_parse_i32(argv[1], &position) != 0))
  {
    print_usage("motor <position>");
    return 1;
  }
  if (af_busy())
  {
    return 1;
  }
  rc = motor_move_to(&g_app.motor, position);
  if (rc != 0)
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "ERR motor rc=");
    tel_i32(&line, rc);
    tel_send(&line);
    return 1;
  }
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "MOTOR pos=");
    tel_i32(&line, motor_position(&g_app.motor));
    tel_send(&line);
  }
  return 0;
}

static int cmd_af(int argc, char **argv)
{
  if (argc != 2)
  {
    print_usage("af start|stop|status");
    return 1;
  }

  if (strcmp(argv[1], "start") == 0)
  {
    int rc;
    telemetry_line_t line;

    if (focus_sweep_active(&g_app.sweep))
    {
      tel_text("ERR autofocus already running");
      return 1;
    }
    if (!motor_ready(&g_app.motor))
    {
      tel_text("ERR motor not ready");
      return 1;
    }
    /* Periodic streaming would add captures between sweep points. */
    g_app.set.stream = false;
    g_app.af_have_result = false;
    rc = focus_sweep_start(&g_app.sweep);
    if (rc != 0)
    {
      tel_begin(&line);
      tel_str(&line, "ERR af start rc=");
      tel_i32(&line, rc);
      tel_send(&line);
      return 1;
    }
    bsp_led_set(BSP_LED_BLUE, true);
    tel_begin(&line);
    tel_str(&line, "AF,START,");
    tel_i32(&line, g_app.set.scan_min);
    tel_char(&line, ',');
    tel_i32(&line, g_app.set.scan_max);
    tel_char(&line, ',');
    tel_i32(&line, g_app.set.coarse_step);
    tel_char(&line, ',');
    tel_i32(&line, g_app.set.fine_step);
    tel_char(&line, ',');
    tel_u32(&line, g_app.set.settle_ms);
    tel_char(&line, ',');
    tel_u32(&line, g_app.set.avg_frames);
    tel_char(&line, ',');
    tel_str(&line, focus_metric_kind_name(g_app.set.metric));
    tel_send(&line);
    return 0;
  }

  if (strcmp(argv[1], "stop") == 0)
  {
    telemetry_line_t line;
    bool was_active = focus_sweep_active(&g_app.sweep);

    focus_sweep_abort(&g_app.sweep);
    bsp_led_set(BSP_LED_BLUE, false);
    tel_begin(&line);
    tel_str(&line, "AF,STOP,was_active=");
    tel_str(&line, was_active ? "1" : "0");
    tel_str(&line, ",pos=");
    tel_i32(&line, motor_position(&g_app.motor));
    tel_send(&line);
    return 0;
  }

  if (strcmp(argv[1], "status") == 0)
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "AF,STATUS,");
    tel_str(&line, focus_sweep_state_name(focus_sweep_state(&g_app.sweep)));
    tel_char(&line, ',');
    tel_str(&line, focus_sweep_phase_name(focus_sweep_phase(&g_app.sweep)));
    tel_char(&line, ',');
    tel_u32(&line, (uint32_t)g_app.sweep.index + 1u);
    tel_char(&line, '/');
    tel_u32(&line, g_app.sweep.point_count);
    tel_str(&line, ",pos=");
    tel_i32(&line, motor_position(&g_app.motor));
    if (g_app.af_have_result)
    {
      tel_str(&line, ",best=");
      tel_i32(&line, g_app.af_best_pos);
      tel_char(&line, '/');
      tel_fixed(&line, g_app.af_best_score, 3u);
    }
    tel_send(&line);
    return 0;
  }

  print_usage("af start|stop|status");
  return 1;
}

/* ------------------------------------------------------------------------- */
/* Source simulation / telemetry                                              */
/* ------------------------------------------------------------------------- */

static int cmd_source(int argc, char **argv)
{
  app_settings_t next = g_app.set;

  if (argc != 2)
  {
    print_usage("source camera|sim");
    return 1;
  }
  if ((strcmp(argv[1], "camera") == 0) || (strcmp(argv[1], "cam") == 0))
  {
    next.source = APP_SOURCE_CAMERA;
  }
  else if ((strcmp(argv[1], "sim") == 0) ||
           (strcmp(argv[1], "simulated") == 0))
  {
    next.source = APP_SOURCE_SIM;
  }
  else
  {
    print_usage("source camera|sim");
    return 1;
  }

  if (commit_settings(&next, "source") != 0)
  {
    return 1;
  }
  if ((next.source == APP_SOURCE_CAMERA) && (!g_app.capture_ready))
  {
    tel_text("WARN DCMI capture is not initialised");
  }
  return 0;
}

static int cmd_simfocus(int argc, char **argv)
{
  int32_t position;

  if ((argc != 2) || (cli_parse_i32(argv[1], &position) != 0))
  {
    print_usage("simfocus <position>");
    return 1;
  }
  g_app.set.sim_focus_pos = position;
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "OK simfocus=");
    tel_i32(&line, position);
    tel_send(&line);
  }
  return 0;
}

static int cmd_simnoise(int argc, char **argv)
{
  uint32_t percent;

  if ((argc != 2) || (parse_u32_range(argv[1], 0u, 100u, &percent) != 0))
  {
    print_usage("simnoise <0..100>");
    return 1;
  }
  g_app.set.sim_noise_pct = (double)percent;
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "OK simnoise=");
    tel_u32(&line, percent);
    tel_str(&line, "%");
    tel_send(&line);
  }
  return 0;
}

static int cmd_stream(int argc, char **argv)
{
  bool on;

  if ((argc != 2) || (cli_parse_bool(argv[1], &on) != 0))
  {
    print_usage("stream on|off");
    return 1;
  }
  g_app.set.stream = on;
  g_app.stream_next_ms = mcal_time_now_ms();
  tel_text(on ? "OK stream=on" : "OK stream=off");
  return 0;
}

static int cmd_period(int argc, char **argv)
{
  uint32_t ms;

  if ((argc != 2) || (parse_u32_range(argv[1], 20u, 60000u, &ms) != 0))
  {
    print_usage("period <20..60000 ms>");
    return 1;
  }
  g_app.set.stream_period_ms = ms;
  g_app.stream_next_ms = mcal_time_now_ms();
  {
    telemetry_line_t line;
    tel_begin(&line);
    tel_str(&line, "OK period=");
    tel_u32(&line, ms);
    tel_str(&line, "ms");
    tel_send(&line);
  }
  return 0;
}

/* ------------------------------------------------------------------------- */
/* LEDs / reset                                                               */
/* ------------------------------------------------------------------------- */

static int cmd_led(int argc, char **argv)
{
  bsp_led_t led;
  bool all = false;
  bool on = false;
  bool toggle = false;

  if (argc != 3)
  {
    print_usage("led green|blue|red|all on|off|toggle");
    return 1;
  }

  if (strcmp(argv[1], "green") == 0)
  {
    led = BSP_LED_GREEN;
  }
  else if (strcmp(argv[1], "blue") == 0)
  {
    led = BSP_LED_BLUE;
  }
  else if (strcmp(argv[1], "red") == 0)
  {
    led = BSP_LED_RED;
  }
  else if (strcmp(argv[1], "all") == 0)
  {
    led = BSP_LED_GREEN;
    all = true;
  }
  else
  {
    print_usage("led green|blue|red|all on|off|toggle");
    return 1;
  }

  if (strcmp(argv[2], "toggle") == 0)
  {
    toggle = true;
  }
  else if (cli_parse_bool(argv[2], &on) != 0)
  {
    print_usage("led green|blue|red|all on|off|toggle");
    return 1;
  }

  if (all)
  {
    if (toggle)
    {
      bsp_led_toggle(BSP_LED_GREEN);
      bsp_led_toggle(BSP_LED_BLUE);
      bsp_led_toggle(BSP_LED_RED);
    }
    else
    {
      bsp_led_set(BSP_LED_GREEN, on);
      bsp_led_set(BSP_LED_BLUE, on);
      bsp_led_set(BSP_LED_RED, on);
    }
  }
  else if (toggle)
  {
    bsp_led_toggle(led);
  }
  else
  {
    bsp_led_set(led, on);
  }

  tel_text("OK led");
  return 0;
}

static int cmd_reset(int argc, char **argv)
{
  app_settings_t defaults;

  (void)argc;
  (void)argv;

  if (af_busy())
  {
    return 1;
  }
  app_settings_defaults(&defaults);
  return commit_settings(&defaults, "reset defaults");
}

/* ------------------------------------------------------------------------- */
/* Command table                                                              */
/* ------------------------------------------------------------------------- */

static const cli_command_t s_commands[] =
{
  { "status",   "status",                                  "show capture, motor, sweep and UART state", cmd_status },
  { "version",  "version",                                 "firmware and build version",                cmd_version },
  { "cap",      "cap [1..20]",                             "capture N fields and print FRAME lines",    cmd_cap },
  { "dump",     "dump",                                    "send the latest luma field as binary PGM",  cmd_dump },
  { "test",     "test",                                    "run luma/metric/sweep self-tests",          cmd_test },
  { "metric",   "metric tenengrad|laplacian",              "select the focus score",                    cmd_metric },
  { "lap",      "lap on|off",                              "enable/disable Laplacian variance",         cmd_lap },
  { "roi",      "roi auto [pct] | full | <x> <y> <w> <h>", "set the region of interest",                cmd_roi },
  { "scan",     "scan <min> <max>",                        "set the motor scan range",                  cmd_scan },
  { "steps",    "steps <coarse> <fine>",                   "set coarse/fine sweep steps",               cmd_steps },
  { "settle",   "settle <ms>",                             "delay after each motor move",               cmd_settle },
  { "avg",      "avg <1..32>",                             "frames averaged per sweep point",           cmd_avg },
  { "retries",  "retries <0..10>",                         "capture retries per sweep point",           cmd_retries },
  { "motor",    "motor <position>",                        "move the focus motor",                      cmd_motor },
  { "af",       "af start|stop|status",                    "run or inspect the autofocus sweep",        cmd_af },
  { "source",   "source camera|sim",                       "real capture or synthetic score source",    cmd_source },
  { "simfocus", "simfocus <position>",                     "synthetic in-focus position",               cmd_simfocus },
  { "simnoise", "simnoise <0..100>",                       "synthetic score noise in percent",          cmd_simnoise },
  { "stream",   "stream on|off",                           "periodic FRAME telemetry",                  cmd_stream },
  { "period",   "period <ms>",                             "streaming period (20..60000 ms)",           cmd_period },
  { "led",      "led green|blue|red|all on|off|toggle",    "control the user LEDs",                     cmd_led },
  { "reset",    "reset",                                   "restore default settings",                  cmd_reset },
};

void app_cli_init(void)
{
  cli_init(s_commands, sizeof(s_commands) / sizeof(s_commands[0]));
}
