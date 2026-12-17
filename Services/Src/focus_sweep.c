/**
 * @file    focus_sweep.c
 * @ingroup focus_sweep
 * @brief   Services: non-blocking coarse/fine autofocus sweep.
 */
#include "focus_sweep.h"
#include <stddef.h>
#include <string.h>

static uint16_t count_points(int32_t lo, int32_t hi, int32_t step)
{
  if (hi < lo)
  {
    return 0u;
  }
  return (uint16_t)(((hi - lo) / step) + 1);
}

static int32_t point_position(const focus_sweep_t *sweep, uint16_t index)
{
  if (sweep->phase == FOCUS_SWEEP_PHASE_COARSE)
  {
    return sweep->cfg.min_pos + ((int32_t)index * sweep->cfg.coarse_step);
  }
  if (sweep->phase == FOCUS_SWEEP_PHASE_FINE)
  {
    return sweep->fine_lo + ((int32_t)index * sweep->cfg.fine_step);
  }
  return sweep->best_pos;
}

static void sweep_fail(focus_sweep_t *sweep, int32_t code)
{
  sweep->last_error = code;
  sweep->state = FOCUS_SWEEP_ERROR;
  sweep->active = false;
  if (sweep->events.on_error != NULL)
  {
    sweep->events.on_error(sweep->event_ctx, code);
  }
}

static void emit_point(focus_sweep_t *sweep, int32_t position, double score)
{
  focus_sweep_point_t point;

  point.position = position;
  point.score = score;
  point.index = (uint16_t)(sweep->index + 1u);
  point.total = sweep->point_count;
  point.fine = (sweep->phase == FOCUS_SWEEP_PHASE_FINE);

  if (sweep->events.on_point != NULL)
  {
    sweep->events.on_point(sweep->event_ctx, &point);
  }
}

static void start_move(focus_sweep_t *sweep, int32_t position)
{
  sweep->target_pos = position;
  sweep->state = FOCUS_SWEEP_MOVE;
}

static void select_best(const double *scores, uint16_t count,
                        int32_t lo, int32_t step,
                        int32_t *best_pos, double *best_score)
{
  uint16_t i;
  uint16_t best_i = 0u;

  for (i = 1u; i < count; i++)
  {
    if (scores[i] > scores[best_i])
    {
      best_i = i;
    }
  }
  *best_pos = lo + ((int32_t)best_i * step);
  *best_score = scores[best_i];
}

static void finish_phase(focus_sweep_t *sweep)
{
  if (sweep->phase == FOCUS_SWEEP_PHASE_COARSE)
  {
    select_best(sweep->coarse_scores, sweep->coarse_count,
                sweep->cfg.min_pos, sweep->cfg.coarse_step,
                &sweep->coarse_best_pos, &sweep->coarse_best_score);

    sweep->fine_lo = sweep->coarse_best_pos - sweep->cfg.coarse_step;
    if (sweep->fine_lo < sweep->cfg.min_pos)
    {
      sweep->fine_lo = sweep->cfg.min_pos;
    }
    sweep->fine_hi = sweep->coarse_best_pos + sweep->cfg.coarse_step;
    if (sweep->fine_hi > sweep->cfg.max_pos)
    {
      sweep->fine_hi = sweep->cfg.max_pos;
    }
    sweep->fine_count = count_points(sweep->fine_lo, sweep->fine_hi,
                                     sweep->cfg.fine_step);
    if (sweep->fine_count == 0u)
    {
      sweep->fine_count = 1u;
    }

    sweep->phase = FOCUS_SWEEP_PHASE_FINE;
    sweep->index = 0u;
    sweep->point_count = sweep->fine_count;
    start_move(sweep, sweep->fine_lo);
  }
  else if (sweep->phase == FOCUS_SWEEP_PHASE_FINE)
  {
    select_best(sweep->fine_scores, sweep->fine_count,
                sweep->fine_lo, sweep->cfg.fine_step,
                &sweep->best_pos, &sweep->best_score);

    sweep->phase = FOCUS_SWEEP_PHASE_RETURN;
    sweep->target_pos = sweep->best_pos;
    sweep->state = FOCUS_SWEEP_RETURN_MOVE;
  }
  else
  {
    sweep_fail(sweep, FOCUS_SWEEP_ERR_CONFIG);
  }
}

int focus_sweep_init(focus_sweep_t *sweep, const focus_sweep_config_t *config,
                     const focus_sweep_io_t *io,
                     const focus_sweep_events_t *events, void *event_ctx)
{
  uint16_t coarse_count;
  uint32_t worst_fine_count;

  if ((sweep == NULL) || (config == NULL) || (io == NULL) ||
      (io->move_to == NULL) || (io->measure == NULL) || (io->now_ms == NULL))
  {
    return FOCUS_SWEEP_ERR_CONFIG;
  }
  if ((config->min_pos > config->max_pos) ||
      (config->coarse_step < 1) || (config->fine_step < 1) ||
      (config->avg_frames < 1u))
  {
    return FOCUS_SWEEP_ERR_CONFIG;
  }

  coarse_count = count_points(config->min_pos, config->max_pos,
                              config->coarse_step);
  if ((coarse_count == 0u) || (coarse_count > FOCUS_SWEEP_MAX_POINTS))
  {
    return FOCUS_SWEEP_ERR_CONFIG;
  }
  worst_fine_count = ((uint32_t)(2 * config->coarse_step) /
                      (uint32_t)config->fine_step) + 1u;
  if (worst_fine_count > FOCUS_SWEEP_MAX_POINTS)
  {
    return FOCUS_SWEEP_ERR_CONFIG;
  }

  memset(sweep, 0, sizeof(*sweep));
  sweep->cfg = *config;
  sweep->io = *io;
  if (events != NULL)
  {
    sweep->events = *events;
  }
  sweep->event_ctx = event_ctx;
  sweep->state = FOCUS_SWEEP_IDLE;
  sweep->phase = FOCUS_SWEEP_PHASE_COARSE;
  sweep->coarse_count = coarse_count;
  sweep->point_count = coarse_count;
  sweep->coarse_best_pos = config->min_pos;
  sweep->best_pos = config->min_pos;
  return 0;
}

int focus_sweep_start(focus_sweep_t *sweep)
{
  if ((sweep == NULL) || (sweep->io.move_to == NULL))
  {
    return FOCUS_SWEEP_ERR_CONFIG;
  }

  sweep->active = true;
  sweep->last_error = 0;
  sweep->phase = FOCUS_SWEEP_PHASE_COARSE;
  sweep->index = 0u;
  sweep->point_count = sweep->coarse_count;
  sweep->coarse_best_score = 0.0;
  sweep->best_score = 0.0;
  sweep->score_sum = 0.0;
  sweep->avg_count = 0u;
  sweep->retries = 0u;
  sweep->start_ms = sweep->io.now_ms(sweep->io.ctx);
  memset(sweep->coarse_scores, 0, sizeof(sweep->coarse_scores));
  memset(sweep->fine_scores, 0, sizeof(sweep->fine_scores));
  start_move(sweep, sweep->cfg.min_pos);
  return 0;
}

void focus_sweep_step(focus_sweep_t *sweep)
{
  uint32_t now;

  if ((sweep == NULL) || (!sweep->active))
  {
    return;
  }

  switch (sweep->state)
  {
    case FOCUS_SWEEP_MOVE:
      if (sweep->io.move_to(sweep->io.ctx, sweep->target_pos) != 0)
      {
        sweep_fail(sweep, FOCUS_SWEEP_ERR_MOVE);
        return;
      }
      sweep->move_ms = sweep->io.now_ms(sweep->io.ctx);
      sweep->state = FOCUS_SWEEP_SETTLE;
      break;

    case FOCUS_SWEEP_SETTLE:
      now = sweep->io.now_ms(sweep->io.ctx);
      if ((uint32_t)(now - sweep->move_ms) >= sweep->cfg.settle_ms)
      {
        sweep->score_sum = 0.0;
        sweep->avg_count = 0u;
        sweep->retries = 0u;
        sweep->state = FOCUS_SWEEP_MEASURE;
      }
      break;

    case FOCUS_SWEEP_MEASURE:
    {
      double score = 0.0;
      if (sweep->io.measure(sweep->io.ctx, &score) != 0)
      {
        if (sweep->retries >= sweep->cfg.max_retries)
        {
          sweep_fail(sweep, FOCUS_SWEEP_ERR_MEASURE);
          return;
        }
        sweep->retries++;
        break;
      }
      if (score != score) /* NaN guard */
      {
        score = 0.0;
      }
      sweep->score_sum += score;
      sweep->avg_count++;
      if (sweep->avg_count < sweep->cfg.avg_frames)
      {
        break;
      }

      score = sweep->score_sum / (double)sweep->avg_count;
      if (sweep->phase == FOCUS_SWEEP_PHASE_COARSE)
      {
        sweep->coarse_scores[sweep->index] = score;
      }
      else
      {
        sweep->fine_scores[sweep->index] = score;
      }
      emit_point(sweep, sweep->target_pos, score);

      if ((uint16_t)(sweep->index + 1u) < sweep->point_count)
      {
        sweep->index++;
        start_move(sweep, point_position(sweep, sweep->index));
      }
      else
      {
        finish_phase(sweep);
      }
      break;
    }

    case FOCUS_SWEEP_RETURN_MOVE:
      if (sweep->io.move_to(sweep->io.ctx, sweep->target_pos) != 0)
      {
        sweep_fail(sweep, FOCUS_SWEEP_ERR_MOVE);
        return;
      }
      sweep->return_ms = sweep->io.now_ms(sweep->io.ctx);
      sweep->state = FOCUS_SWEEP_RETURN_SETTLE;
      break;

    case FOCUS_SWEEP_RETURN_SETTLE:
      now = sweep->io.now_ms(sweep->io.ctx);
      if ((uint32_t)(now - sweep->return_ms) >= sweep->cfg.settle_ms)
      {
        focus_sweep_summary_t summary;
        summary.best_position = sweep->best_pos;
        summary.best_score = sweep->best_score;
        summary.coarse_best_position = sweep->coarse_best_pos;
        summary.coarse_best_score = sweep->coarse_best_score;
        summary.coarse_points = sweep->coarse_count;
        summary.fine_points = sweep->fine_count;
        summary.elapsed_ms = (uint32_t)(now - sweep->start_ms);
        sweep->state = FOCUS_SWEEP_DONE;
        sweep->active = false;
        if (sweep->events.on_done != NULL)
        {
          sweep->events.on_done(sweep->event_ctx, &summary);
        }
      }
      break;

    case FOCUS_SWEEP_IDLE:
    case FOCUS_SWEEP_DONE:
    case FOCUS_SWEEP_ERROR:
    default:
      break;
  }
}

void focus_sweep_abort(focus_sweep_t *sweep)
{
  if (sweep == NULL)
  {
    return;
  }
  if (sweep->active)
  {
    sweep->active = false;
    sweep->state = FOCUS_SWEEP_IDLE;
  }
}

bool focus_sweep_active(const focus_sweep_t *sweep)
{
  return (sweep != NULL) && sweep->active;
}

focus_sweep_state_t focus_sweep_state(const focus_sweep_t *sweep)
{
  return (sweep != NULL) ? sweep->state : FOCUS_SWEEP_IDLE;
}

focus_sweep_phase_t focus_sweep_phase(const focus_sweep_t *sweep)
{
  return (sweep != NULL) ? sweep->phase : FOCUS_SWEEP_PHASE_COARSE;
}

int32_t focus_sweep_last_error(const focus_sweep_t *sweep)
{
  return (sweep != NULL) ? sweep->last_error : 0;
}

const char *focus_sweep_state_name(focus_sweep_state_t state)
{
  switch (state)
  {
    case FOCUS_SWEEP_IDLE:          return "idle";
    case FOCUS_SWEEP_MOVE:          return "move";
    case FOCUS_SWEEP_SETTLE:        return "settle";
    case FOCUS_SWEEP_MEASURE:       return "measure";
    case FOCUS_SWEEP_RETURN_MOVE:   return "return-move";
    case FOCUS_SWEEP_RETURN_SETTLE: return "return-settle";
    case FOCUS_SWEEP_DONE:          return "done";
    case FOCUS_SWEEP_ERROR:         return "error";
    default:                        return "?";
  }
}

const char *focus_sweep_phase_name(focus_sweep_phase_t phase)
{
  switch (phase)
  {
    case FOCUS_SWEEP_PHASE_COARSE: return "coarse";
    case FOCUS_SWEEP_PHASE_FINE:   return "fine";
    case FOCUS_SWEEP_PHASE_RETURN: return "return";
    default:                       return "?";
  }
}

/* ------------------------------------------------------------------------- */
/* Built-in synthetic self-test                                               */
/* ------------------------------------------------------------------------- */

typedef struct
{
  int32_t  position;
  int32_t  peak;
  uint32_t now;
  uint32_t moves;
  uint32_t measures;
} sweep_test_ctx_t;

static int sweep_test_move(void *ctx, int32_t position)
{
  sweep_test_ctx_t *t = (sweep_test_ctx_t *)ctx;

  t->position = position;
  t->moves++;
  return 0;
}

static int sweep_test_measure(void *ctx, double *score)
{
  sweep_test_ctx_t *t = (sweep_test_ctx_t *)ctx;
  int32_t d = t->position - t->peak;

  if (d < 0)
  {
    d = -d;
  }
  *score = 1000.0 - (double)d;
  if (*score < 0.0)
  {
    *score = 0.0;
  }
  t->measures++;
  return 0;
}

static uint32_t sweep_test_now(void *ctx)
{
  sweep_test_ctx_t *t = (sweep_test_ctx_t *)ctx;

  t->now += 10u;
  return t->now;
}

int focus_sweep_selftest(void)
{
  focus_sweep_t sweep;
  focus_sweep_config_t cfg;
  focus_sweep_io_t io;
  sweep_test_ctx_t ctx;
  uint32_t guard = 0u;
  int rc;

  memset(&ctx, 0, sizeof(ctx));
  ctx.peak = 437;

  cfg.min_pos = 0;
  cfg.max_pos = 1000;
  cfg.coarse_step = 100;
  cfg.fine_step = 20;
  cfg.settle_ms = 0u;
  cfg.avg_frames = 1u;
  cfg.max_retries = 0u;

  io.move_to = sweep_test_move;
  io.measure = sweep_test_measure;
  io.now_ms = sweep_test_now;
  io.ctx = &ctx;

  rc = focus_sweep_init(&sweep, &cfg, &io, NULL, NULL);
  if (rc != 0)
  {
    return 0;
  }
  if (focus_sweep_start(&sweep) != 0)
  {
    return 0;
  }

  while (focus_sweep_active(&sweep) && (guard < 10000u))
  {
    focus_sweep_step(&sweep);
    guard++;
  }

  if (focus_sweep_state(&sweep) != FOCUS_SWEEP_DONE)
  {
    return 0;
  }
  /* Coarse grid hits 400, fine grid around it hits 440. */
  if (sweep.best_pos != 440)
  {
    return 0;
  }
  if ((sweep.coarse_best_pos != 400) || (sweep.fine_count != 11u))
  {
    return 0;
  }
  if (sweep.best_score != 997.0)
  {
    return 0;
  }
  if ((sweep.coarse_count != 11u) || (ctx.moves < 2u) || (ctx.measures < 12u))
  {
    return 0;
  }
  return 1;
}
