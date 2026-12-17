/**
 * @file    motor.h
 * @brief   ECUAL: generic focus motor abstraction.
 *
 * The autofocus logic only sees logical positions (int32_t) and a blocking
 * move_to() call. A backend implements the electrical interface:
 *
 *   - motor_sim_ops : software-only backend used today (instant moves).
 *   - a future stepper/servo backend can implement the same ops and be passed
 *     to motor_init() without touching the focus sweep code.
 *
 * The backend owns any real-time signalling (STEP/DIR pulses, encoder reads,
 * end stops). move_to() is allowed to block until the motor has settled;
 * the focus sweep adds its own settling delay on top.
 */
#ifndef MOTOR_H
#define MOTOR_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct
{
  const char *name;
  /** @return 0 on success. Called once with the configured logical range. */
  int (*init)(void *ctx, int32_t min_pos, int32_t max_pos);
  /** Blocking absolute move. @return 0 on success. */
  int (*move_to)(void *ctx, int32_t target);
  /** Read back the current logical position. @return 0 on success. */
  int (*get_position)(void *ctx, int32_t *pos);
  /** Optional clean-up. */
  void (*deinit)(void *ctx);
} motor_backend_ops_t;

typedef struct
{
  const motor_backend_ops_t *ops;
  void *ctx;
  int32_t min_pos;
  int32_t max_pos;
  int32_t position;
  bool    ready;
} motor_t;

/**
 * @brief Bind a backend to a motor instance and initialise it.
 * @return 0 on success, negative on error.
 */
int motor_init(motor_t *motor, const motor_backend_ops_t *ops, void *ctx,
               int32_t min_pos, int32_t max_pos);

/**
 * @brief Move to an absolute logical position, clamped to the valid range.
 * @return 0 on success, negative on backend error or bad state.
 */
int motor_move_to(motor_t *motor, int32_t target);

/** @return last known logical position (no backend transaction). */
int32_t motor_position(const motor_t *motor);

/** @return true when motor_init() succeeded. */
bool motor_ready(const motor_t *motor);

/* ------------------------------------------------------------------------- */
/* Simulated backend                                                          */
/* ------------------------------------------------------------------------- */

typedef struct
{
  int32_t position;
} motor_sim_t;

extern const motor_backend_ops_t motor_sim_ops;

#ifdef __cplusplus
}
#endif

#endif /* MOTOR_H */
