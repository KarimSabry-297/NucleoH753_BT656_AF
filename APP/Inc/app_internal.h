/**
 * @file    app_internal.h
 * @ingroup app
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

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup app_internal Application internals
 * @ingroup app
 * @brief Settings, runtime context and glue helpers shared inside the APP layer.
 * @{
 */

/** @brief Firmware version string reported in the banner, @c version and @c status. */
#define APP_FW_VERSION "1.0.0"

/** @brief Active measurement source (real DCMI camera path or synthetic source). */
typedef enum
{
  APP_SOURCE_CAMERA = 0,  /**< Capture real fields through the DCMI */
  APP_SOURCE_SIM    = 1   /**< Generate a synthetic Lorentzian focus score */
} app_source_t;

/** @brief Runtime-configurable autofocus, ROI, source and streaming settings. */
typedef struct
{
  focus_metric_kind_t metric;              /**< Score used for peak search */
  bool                compute_laplacian;   /**< Also compute Laplacian symmetry */
  bool                roi_auto;            /**< true: centred percentage ROI */
  uint8_t             roi_percent;         /**< Central ROI percentage when roi_auto */
  focus_roi_t         roi;                 /**< Effective/requested ROI in pixels */
  int32_t             scan_min;            /**< First scan position */
  int32_t             scan_max;            /**< Last scan position */
  int32_t             coarse_step;         /**< Coarse step */
  int32_t             fine_step;           /**< Fine step */
  uint32_t            settle_ms;           /**< Settle delay after moves (ms) */
  uint16_t            avg_frames;          /**< Frames averaged per point */
  uint8_t             retries;             /**< Measurement retries per point */
  bool                stream;              /**< Periodic FRAME streaming enabled */
  uint32_t            stream_period_ms;    /**< FRAME streaming period (ms) */
  app_source_t        source;              /**< Camera (DCMI) or sim source */
  int32_t             sim_focus_pos;       /**< Synthetic focus peak position */
  double              sim_noise_pct;       /**< Synthetic noise amplitude (%) */
} app_settings_t;

/** @brief Global application state shared by the superloop and CLI handlers. */
typedef struct
{
  app_settings_t         set;              /**< Active settings */
  motor_t                motor;            /**< Bound motor instance */
  motor_sim_t            motor_sim;        /**< Simulated backend state */
  focus_sweep_t          sweep;            /**< Autofocus sweep state machine */
  bool                   capture_ready;    /**< DCMI capture initialised successfully */
  bool                   have_last_capture;/**< last_capture holds a valid field */
  focus_capture_result_t last_capture;     /**< Most recent camera capture result */
  uint32_t               frames_measured;  /**< Frames measured since boot */
  uint32_t               af_runs;          /**< Number of completed AF sweeps */
  bool                   af_have_result;   /**< Last AF result fields are valid */
  int32_t                af_best_pos;      /**< Last AF best position */
  double                 af_best_score;    /**< Last AF best score */
  uint32_t               af_best_ms;       /**< Timestamp of the last AF result */
  uint32_t               stream_next_ms;   /**< Next streaming capture deadline */
  uint32_t               led_green_ms;     /**< Last green heartbeat toggle */
  uint32_t               boot_ms;          /**< Boot timestamp in ms */
  int32_t                last_error_code;  /**< Most recent error code */
  uint32_t               last_error_ms;    /**< Timestamp of the most recent error */
  uint32_t               sim_rng;          /**< LCG state for synthetic noise */
  uint32_t               sim_seq;          /**< Synthetic capture sequence number */
} app_ctx_t;

/** @brief Single global application context. */
extern app_ctx_t g_app;

/* app.c helpers used by app_cli.c */
/**
 * @brief Fill @p set with the compiled-in default settings.
 * @param set Destination settings structure.
 */
void app_settings_defaults(app_settings_t *set);

/**
 * @brief Validate ranges, step counts and ROI of a settings structure.
 * @param set Candidate settings.
 * @return 0 if valid, -1 otherwise.
 */
int  app_validate_settings(const app_settings_t *set);

/**
 * @brief Validate and atomically apply settings while the sweep is idle.
 * @param set Candidate settings.
 * @return 0 on success, -1 if invalid or a sweep is active.
 */
int  app_apply_settings(const app_settings_t *set);

/** @brief Recompute the centred ROI when @c roi_auto is enabled. */
void app_update_roi();

/**
 * @brief Rebuild the sweep state machine from @ref g_app settings.
 * @return 0 on success, negative if the configuration is invalid.
 */
int  app_rebuild_sweep(void);

/**
 * @brief Perform one capture (camera or synthetic) and compute its score.
 * @param result Destination capture result and metric values.
 * @param score  Destination focus score.
 * @return 0 on success, negative on capture error.
 */
int  app_measure_result(focus_capture_result_t *result, double *score);

/**
 * @brief Perform one capture and return only the focus score.
 * @param score Destination focus score.
 * @return 0 on success, negative on capture error.
 */
int  app_measure_score(double *score);

/**
 * @brief Emit one FRAME telemetry line.
 * @param result Capture result to report.
 * @param score  Focus score to report.
 */
void app_print_frame(const focus_capture_result_t *result, double score);

/** @brief Emit the multi-line STATUS report. */
void app_print_status(void);

/**
 * @brief Record an error code and its timestamp for status/LED reporting.
 * @param code Error code to record.
 */
void app_note_error(int32_t code);

/** @brief Register the application command table with the CLI parser. */
void app_cli_init(void);

/**
 * @brief Return the telemetry source name ("camera" or "sim").
 * @param source Source selector.
 * @return Static lowercase name string.
 */
const char *app_source_name(app_source_t source);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* APP_INTERNAL_H */
