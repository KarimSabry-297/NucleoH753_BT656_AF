/**
 * @file    motor.h
 * @ingroup ecual
 * @brief   ECUAL: generic focus motor abstraction.
 *
 * The autofocus logic only sees logical positions (int32_t) and a blocking
 * move_to() call. A backend implements the electrical interface:
 *
 *   - @ref motor_sim_ops : software-only backend used today (instant moves).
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

/**
 * @defgroup motor Focus motor
 * @ingroup ecual
 * @brief Backend-agnostic motor contract plus the built-in simulated backend.
 * @{
 */

/** @brief Electrical backend operations implementing a focus motor. */
typedef struct
{
  const char *name;   /**< Short backend name shown in status telemetry */
  /** @brief Initialise the backend. @return 0 on success. Called once with the configured logical range. */
  int (*init)(void *ctx, int32_t min_pos, int32_t max_pos);
  /** @brief Blocking absolute move. @return 0 on success. */
  int (*move_to)(void *ctx, int32_t target);
  /** @brief Read back the current logical position. @return 0 on success. */
  int (*get_position)(void *ctx, int32_t *pos);
  /** @brief Optional clean-up hook; may be NULL. */
  void (*deinit)(void *ctx);
} motor_backend_ops_t;

/** @brief Runtime instance binding a backend and its context to a logical axis. */
typedef struct
{
  const motor_backend_ops_t *ops;  /**< Bound backend operations */
  void     *ctx;                   /**< Opaque backend context */
  int32_t   min_pos;               /**< Minimum allowed logical position */
  int32_t   max_pos;               /**< Maximum allowed logical position */
  int32_t   position;              /**< Last known logical position */
  bool      ready;                 /**< true after successful initialization */
} motor_t;

/**
 * @brief Bind a backend to a motor instance and initialise it.
 * @param motor   Motor instance to populate.
 * @param ops     Backend vtable; must provide a non-NULL @c move_to.
 * @param ctx     Opaque context passed to the backend callbacks.
 * @param min_pos Minimum logical position.
 * @param max_pos Maximum logical position; must be >= @p min_pos.
 * @return 0 on success, -1 on invalid arguments, -2 if backend init failed.
 */
int motor_init(motor_t *motor, const motor_backend_ops_t *ops, void *ctx,
               int32_t min_pos, int32_t max_pos);

/**
 * @brief Move to an absolute logical position, clamped to the valid range.
 * @param motor  Initialised motor instance.
 * @param target Requested logical position.
 * @return 0 on success, -1 if the motor is not ready, -2 on backend error.
 */
int motor_move_to(motor_t *motor, int32_t target);

/**
 * @brief Read the last known logical position without a backend transaction.
 * @param motor Motor instance, or NULL.
 * @return Last known position, or 0 when @p motor is NULL.
 */
int32_t motor_position(const motor_t *motor);

/**
 * @brief Test whether a motor instance was initialised successfully.
 * @param motor Motor instance, or NULL.
 * @return true when ready.
 */
bool motor_ready(const motor_t *motor);

/* ------------------------------------------------------------------------- */
/* Simulated backend                                                          */
/* ------------------------------------------------------------------------- */

/** @brief State of the software-only simulated motor backend. */
typedef struct
{
  int32_t position;  /**< Current simulated position */
} motor_sim_t;

/** @brief Backend operations table for the simulated motor ("sim"). */
extern const motor_backend_ops_t motor_sim_ops;

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MOTOR_H */
