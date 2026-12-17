/**
 * @file    focus_sweep.h
 * @ingroup services
 * @brief   Services: non-blocking coarse/fine autofocus sweep state machine.
 *
 * The sweep is deliberately free of hardware and RTOS dependencies. The
 * application supplies:
 *   - move_to()  : absolute motor move (blocking until settled),
 *   - measure()  : blocking capture of one frame + focus score,
 *   - now_ms()   : millisecond timebase.
 *
 * Call focus_sweep_step() from the main superloop. Each call performs at most
 * one blocking motor move or one frame capture, so CLI commands and other
 * work can still interleave between steps.
 */
#ifndef FOCUS_SWEEP_H
#define FOCUS_SWEEP_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup focus_sweep Autofocus sweep state machine
 * @ingroup services
 * @brief Coarse-to-fine sweep, frame averaging, settle timing, retries and final return move.
 * @{
 */

/** @brief Maximum number of stored positions in one sweep phase. */
#define FOCUS_SWEEP_MAX_POINTS 64u

/** @brief Error codes reported through on_error() and last_error. */
#define FOCUS_SWEEP_ERR_CONFIG   (-1)  /**< Invalid configuration or API arguments */
#define FOCUS_SWEEP_ERR_MOVE     (-2)  /**< Motor move callback returned non-zero */
#define FOCUS_SWEEP_ERR_MEASURE  (-3)  /**< Measurement failed after all retries */

/** @brief States traversed by each sweep point and by the final return move. */
typedef enum
{
  FOCUS_SWEEP_IDLE = 0,       /**< No sweep active; ready for start() */
  FOCUS_SWEEP_MOVE,           /**< Moving to the next point */
  FOCUS_SWEEP_SETTLE,         /**< Waiting settle_ms after a move */
  FOCUS_SWEEP_MEASURE,        /**< Averaging avg_frames frame measurements */
  FOCUS_SWEEP_RETURN_MOVE,    /**< Moving to the best position */
  FOCUS_SWEEP_RETURN_SETTLE,  /**< Settling at the best position before DONE */
  FOCUS_SWEEP_DONE,           /**< Sweep completed successfully */
  FOCUS_SWEEP_ERROR           /**< Sweep aborted after an error */
} focus_sweep_state_t;

/** @brief Current sweep pass. */
typedef enum
{
  FOCUS_SWEEP_PHASE_COARSE = 0,  /**< Full-range coarse scan */
  FOCUS_SWEEP_PHASE_FINE = 1,    /**< Fine scan around the best coarse point */
  FOCUS_SWEEP_PHASE_RETURN = 2   /**< Final move to the best fine position */
} focus_sweep_phase_t;

/** @brief Hardware callbacks injected into the sweep engine. */
typedef struct
{
  /** @brief Absolute motor move; @return 0 on success. */
  int      (*move_to)(void *ctx, int32_t position);
  /** @brief Measure one focus score; @return 0 on success. */
  int      (*measure)(void *ctx, double *score);
  /** @brief Read the free-running millisecond clock. */
  uint32_t (*now_ms)(void *ctx);
  /** @brief Opaque context passed to every IO callback. */
  void     *ctx;
} focus_sweep_io_t;

/** @brief Validated sweep parameters. */
typedef struct
{
  int32_t  min_pos;      /**< First scan position (inclusive) */
  int32_t  max_pos;      /**< Last scan position (inclusive) */
  int32_t  coarse_step;  /**< Coarse pass step, must be >= 1 */
  int32_t  fine_step;    /**< Fine pass step, must be >= 1 */
  uint32_t settle_ms;    /**< Delay after each move before measuring */
  uint16_t avg_frames;   /**< Frames averaged per position, must be >= 1 */
  uint8_t  max_retries;  /**< Measurement retries per point before failing */
} focus_sweep_config_t;

/** @brief One completed sweep point, reported through on_point(). */
typedef struct
{
  int32_t  position;  /**< Motor position of this point */
  double   score;     /**< Average focus score at this position */
  uint16_t index;     /**< 1-based index within the phase */
  uint16_t total;     /**< Total points in the phase */
  bool     fine;      /**< true for the fine pass, false for coarse */
} focus_sweep_point_t;

/** @brief Final sweep result, reported through on_done(). */
typedef struct
{
  int32_t  best_position;          /**< Best fine-pass position (motor returns here) */
  double   best_score;             /**< Score at best_position */
  int32_t  coarse_best_position;   /**< Best coarse-pass position */
  double   coarse_best_score;      /**< Score at coarse_best_position */
  uint16_t coarse_points;          /**< Number of coarse points measured */
  uint16_t fine_points;            /**< Number of fine points measured */
  uint32_t elapsed_ms;             /**< Total sweep duration in ms */
} focus_sweep_summary_t;

/** @brief Optional progress and completion callbacks. */
typedef struct
{
  void (*on_point)(void *ctx, const focus_sweep_point_t *point);        /**< Point completed */
  void (*on_done)(void *ctx, const focus_sweep_summary_t *summary);    /**< Sweep finished */
  void (*on_error)(void *ctx, int32_t code);                           /**< Sweep failed */
} focus_sweep_events_t;

/** @brief Complete sweep state; allocated by the application. */
typedef struct
{
  focus_sweep_config_t   cfg;           /**< Validated configuration */
  focus_sweep_io_t       io;            /**< Bound IO callbacks */
  focus_sweep_events_t   events;        /**< Optional event callbacks */
  void                  *event_ctx;     /**< Context passed to event callbacks */

  focus_sweep_state_t    state;         /**< Current FSM state */
  focus_sweep_phase_t    phase;         /**< Current coarse/fine/return phase */
  bool                   active;        /**< true while a sweep is running */
  int32_t                last_error;    /**< Last error code, 0 if none */

  uint16_t               index;         /**< Zero-based current point index */
  uint16_t               point_count;   /**< Points in the current phase */
  int32_t                fine_lo;       /**< Lower bound of the fine range */
  int32_t                fine_hi;       /**< Upper bound of the fine range */
  int32_t                target_pos;    /**< Position of the current move */

  uint32_t               move_ms;       /**< Timestamp of the last move */
  uint32_t               return_ms;     /**< Timestamp of the return move */
  uint32_t               start_ms;      /**< Sweep start timestamp */

  double                 score_sum;     /**< Accumulator for frame averaging */
  uint16_t               avg_count;     /**< Frames accumulated at this point */
  uint8_t                retries;       /**< Retries used at this point */

  double                 coarse_scores[FOCUS_SWEEP_MAX_POINTS]; /**< Coarse scores */
  double                 fine_scores[FOCUS_SWEEP_MAX_POINTS];   /**< Fine scores */
  uint16_t               coarse_count;  /**< Number of coarse points */
  uint16_t               fine_count;    /**< Number of fine points */
  int32_t                coarse_best_pos;   /**< Best coarse position */
  double                 coarse_best_score; /**< Best coarse score */
  int32_t                best_pos;      /**< Best fine position */
  double                 best_score;    /**< Best fine score */
} focus_sweep_t;

/**
 * @brief Validate the configuration and bind the IO/event callbacks.
 * @param sweep     Sweep instance to initialise.
 * @param config    Sweep parameters; checked against @ref FOCUS_SWEEP_MAX_POINTS.
 * @param io        Required callbacks: move_to, measure and now_ms.
 * @param events    Optional event callbacks; may be NULL.
 * @param event_ctx Opaque context passed to the event callbacks.
 * @return 0 on success, @ref FOCUS_SWEEP_ERR_CONFIG on invalid arguments.
 */
int focus_sweep_init(focus_sweep_t *sweep, const focus_sweep_config_t *config,
                     const focus_sweep_io_t *io,
                     const focus_sweep_events_t *events, void *event_ctx);

/**
 * @brief Start a new coarse + fine sweep at min_pos.
 * @param sweep Initialised sweep instance.
 * @return 0 on success, @ref FOCUS_SWEEP_ERR_CONFIG on bad state.
 */
int focus_sweep_start(focus_sweep_t *sweep);

/**
 * @brief Advance the state machine by at most one move or one measurement.
 * @param sweep Active sweep instance.
 */
void focus_sweep_step(focus_sweep_t *sweep);

/**
 * @brief Abort the current sweep without moving the motor.
 * @param sweep Sweep instance; safe to call when idle.
 */
void focus_sweep_abort(focus_sweep_t *sweep);

/** @brief Check whether a sweep is currently running. @param sweep Sweep instance. @return true if active. */
bool focus_sweep_active(const focus_sweep_t *sweep);

/** @brief Read the current state. @param sweep Sweep instance. @return FSM state, IDLE for NULL. */
focus_sweep_state_t focus_sweep_state(const focus_sweep_t *sweep);

/** @brief Read the current phase. @param sweep Sweep instance. @return Sweep phase, COARSE for NULL. */
focus_sweep_phase_t focus_sweep_phase(const focus_sweep_t *sweep);

/** @brief Read the last error code. @param sweep Sweep instance. @return Error code, 0 for NULL. */
int32_t focus_sweep_last_error(const focus_sweep_t *sweep);

/** @brief Return a lowercase state name for telemetry. @param state State value. @return Name string. */
const char *focus_sweep_state_name(focus_sweep_state_t state);

/** @brief Return a lowercase phase name for telemetry. @param phase Phase value. @return Name string. */
const char *focus_sweep_phase_name(focus_sweep_phase_t phase);

/**
 * @brief Built-in synthetic sweep test (fake motor, linear peak at 437).
 * @return 1 on pass, 0 on failure.
 */
int focus_sweep_selftest(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_SWEEP_H */
