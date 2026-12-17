/**
 * @file    focus_sweep.h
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

#define FOCUS_SWEEP_MAX_POINTS 64u

typedef enum
{
  FOCUS_SWEEP_IDLE = 0,
  FOCUS_SWEEP_MOVE,
  FOCUS_SWEEP_SETTLE,
  FOCUS_SWEEP_MEASURE,
  FOCUS_SWEEP_RETURN_MOVE,
  FOCUS_SWEEP_RETURN_SETTLE,
  FOCUS_SWEEP_DONE,
  FOCUS_SWEEP_ERROR
} focus_sweep_state_t;

typedef enum
{
  FOCUS_SWEEP_PHASE_COARSE = 0,
  FOCUS_SWEEP_PHASE_FINE = 1,
  FOCUS_SWEEP_PHASE_RETURN = 2
} focus_sweep_phase_t;

typedef struct
{
  int      (*move_to)(void *ctx, int32_t position);
  int      (*measure)(void *ctx, double *score);
  uint32_t (*now_ms)(void *ctx);
  void     *ctx;
} focus_sweep_io_t;

typedef struct
{
  int32_t  min_pos;
  int32_t  max_pos;
  int32_t  coarse_step;
  int32_t  fine_step;
  uint32_t settle_ms;
  uint16_t avg_frames;
  uint8_t  max_retries;
} focus_sweep_config_t;

typedef struct
{
  int32_t  position;
  double   score;
  uint16_t index;         /*!< 1-based within the phase */
  uint16_t total;
  bool     fine;
} focus_sweep_point_t;

typedef struct
{
  int32_t  best_position;
  double   best_score;
  int32_t  coarse_best_position;
  double   coarse_best_score;
  uint16_t coarse_points;
  uint16_t fine_points;
  uint32_t elapsed_ms;
} focus_sweep_summary_t;

typedef struct
{
  void (*on_point)(void *ctx, const focus_sweep_point_t *point);
  void (*on_done)(void *ctx, const focus_sweep_summary_t *summary);
  void (*on_error)(void *ctx, int32_t code);
} focus_sweep_events_t;

typedef struct
{
  focus_sweep_config_t   cfg;
  focus_sweep_io_t       io;
  focus_sweep_events_t   events;
  void                  *event_ctx;

  focus_sweep_state_t    state;
  focus_sweep_phase_t    phase;
  bool                   active;
  int32_t                last_error;

  uint16_t               index;
  uint16_t               point_count;
  int32_t                fine_lo;
  int32_t                fine_hi;
  int32_t                target_pos;

  uint32_t               move_ms;
  uint32_t               return_ms;
  uint32_t               start_ms;

  double                 score_sum;
  uint16_t               avg_count;
  uint8_t                retries;

  double                 coarse_scores[FOCUS_SWEEP_MAX_POINTS];
  double                 fine_scores[FOCUS_SWEEP_MAX_POINTS];
  uint16_t               coarse_count;
  uint16_t               fine_count;
  int32_t                coarse_best_pos;
  double                 coarse_best_score;
  int32_t                best_pos;
  double                 best_score;
} focus_sweep_t;

/* Error codes reported through on_error() and last_error. */
#define FOCUS_SWEEP_ERR_CONFIG   (-1)
#define FOCUS_SWEEP_ERR_MOVE     (-2)
#define FOCUS_SWEEP_ERR_MEASURE  (-3)

/**
 * @brief Validate the configuration and bind the IO/event callbacks.
 * @return 0 on success, negative on invalid configuration.
 */
int focus_sweep_init(focus_sweep_t *sweep, const focus_sweep_config_t *config,
                     const focus_sweep_io_t *io,
                     const focus_sweep_events_t *events, void *event_ctx);

/** Start a new coarse + fine sweep. @return 0 on success. */
int focus_sweep_start(focus_sweep_t *sweep);

/** Advance the state machine. Call regularly from the main loop. */
void focus_sweep_step(focus_sweep_t *sweep);

/** Abort the current sweep without moving the motor. */
void focus_sweep_abort(focus_sweep_t *sweep);

bool focus_sweep_active(const focus_sweep_t *sweep);

focus_sweep_state_t focus_sweep_state(const focus_sweep_t *sweep);
focus_sweep_phase_t focus_sweep_phase(const focus_sweep_t *sweep);
int32_t focus_sweep_last_error(const focus_sweep_t *sweep);

const char *focus_sweep_state_name(focus_sweep_state_t state);
const char *focus_sweep_phase_name(focus_sweep_phase_t phase);

/** Built-in synthetic sweep test (fake motor, Lorentzian peak). @return 1 pass. */
int focus_sweep_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* FOCUS_SWEEP_H */
