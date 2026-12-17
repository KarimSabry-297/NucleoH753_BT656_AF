/**
 * @file    motor.c
 * @ingroup motor
 * @brief   ECUAL: generic focus motor abstraction + simulated backend.
 */
#include "motor.h"
#include <stddef.h>

int motor_init(motor_t *motor, const motor_backend_ops_t *ops, void *ctx,
               int32_t min_pos, int32_t max_pos)
{
  int rc;

  if ((motor == NULL) || (ops == NULL) || (ops->move_to == NULL) ||
      (min_pos > max_pos))
  {
    return -1;
  }

  motor->ops = ops;
  motor->ctx = ctx;
  motor->min_pos = min_pos;
  motor->max_pos = max_pos;
  motor->position = min_pos;
  motor->ready = false;

  if (ops->init != NULL)
  {
    rc = ops->init(ctx, min_pos, max_pos);
    if (rc != 0)
    {
      return -2;
    }
  }

  if (ops->get_position != NULL)
  {
    int32_t pos = min_pos;
    if (ops->get_position(ctx, &pos) == 0)
    {
      motor->position = pos;
    }
  }

  motor->ready = true;
  return 0;
}

int motor_move_to(motor_t *motor, int32_t target)
{
  int rc;

  if ((motor == NULL) || (!motor->ready) || (motor->ops == NULL))
  {
    return -1;
  }

  if (target < motor->min_pos)
  {
    target = motor->min_pos;
  }
  else if (target > motor->max_pos)
  {
    target = motor->max_pos;
  }

  rc = motor->ops->move_to(motor->ctx, target);
  if (rc != 0)
  {
    return -2;
  }

  motor->position = target;
  return 0;
}

int32_t motor_position(const motor_t *motor)
{
  return (motor != NULL) ? motor->position : 0;
}

bool motor_ready(const motor_t *motor)
{
  return (motor != NULL) && motor->ready;
}

/* ------------------------------------------------------------------------- */
/* Simulated backend                                                          */
/* ------------------------------------------------------------------------- */

static int sim_init(void *ctx, int32_t min_pos, int32_t max_pos)
{
  motor_sim_t *sim = (motor_sim_t *)ctx;

  if (sim == NULL)
  {
    return -1;
  }
  (void)min_pos;
  (void)max_pos;
  sim->position = min_pos;
  return 0;
}

static int sim_move_to(void *ctx, int32_t target)
{
  motor_sim_t *sim = (motor_sim_t *)ctx;

  if (sim == NULL)
  {
    return -1;
  }
  sim->position = target;
  return 0;
}

static int sim_get_position(void *ctx, int32_t *pos)
{
  motor_sim_t *sim = (motor_sim_t *)ctx;

  if ((sim == NULL) || (pos == NULL))
  {
    return -1;
  }
  *pos = sim->position;
  return 0;
}

const motor_backend_ops_t motor_sim_ops =
{
  .name = "sim",
  .init = sim_init,
  .move_to = sim_move_to,
  .get_position = sim_get_position,
  .deinit = NULL
};
