/**
 * @file    app_internal.h
 * @brief   APP-private context shared by app.c and app_cli.c.
 */
#ifndef APP_INTERNAL_H
#define APP_INTERNAL_H

#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "focus_capture.h"
#include "focus_metric.h"
#include "focus_sweep.h"
#include "motor.h"

#define APP_FW_VERSION "1.0.0"

typedef enum
{
  APP_SOURCE_CAMERA = 0,
  APP_SOURCE_SIM    = 1
} app_source_t;

typedef struct
{
  focus_metric_kind_t metric;
  bool                compute_laplacian;

  bool                roi_auto;       /*!< true: centred percent ROI */
  uint8_t             roi_percent;
  focus_roi_t         roi;

  int32_t             scan_min;
  int32_t             scan_max;
  int32_t             coarse_step;
  int32_t             fine_step;
  uint32_t            settle_ms;
  uint16_t            avg_frames;
  uint8_t             retries;

  bool                stream;
  uint32_t            stream_period_ms;

  app_source_t        source;
  int32_t             sim_focus_pos;
  double              sim_noise_pct;
} app_settings_t;

typedef struct
{
  app_settings_t        set;

  motor_t               motor;
  motor_sim_t           motor_sim;

  focus_sweep_t         sweep;

  bool                  capture_ready;
  bool                  have_last_capture;
  focus_capture_result_t last_capture;

  uint32_t              frames_measured;
  uint32_t              af_runs;

  bool                  af_have_result;
  int32_t               af_best_pos;
  double                af_best_score;
  uint32_t              af_best_ms;

  uint32_t              stream_next_ms;
  uint32_t              led_green_ms;
  uint32_t              boot_ms;

  int32_t               last_error_code;
  uint32_t              last_error_ms;

  uint32_t              sim_rng;
  uint32_t              sim_seq;
} app_ctx_t;

extern app_ctx_t g_app;

/* app.c helpers used by app_cli.c */
void app_settings_defaults(app_settings_t *set);
int  app_validate_settings(const app_settings_t *set);
int  app_apply_settings(const app_settings_t *set);
void app_update_roi(void);
int  app_rebuild_sweep(void);

int  app_measure_result(focus_capture_result_t *result, double *score);
int  app_measure_score(double *score);
void app_print_frame(const focus_capture_result_t *result, double score);
void app_print_status(void);
void app_note_error(int32_t code);

void app_cli_init(void);
const char *app_source_name(app_source_t source);

#endif /* APP_INTERNAL_H */
