/**
 * @file    focus_capture.c
 * @ingroup focus_capture
 * @brief   Services: one-shot BT.656 field capture + luma extraction.
 *
 * The raw field is DMA'd into a 414,720-byte buffer placed in AXI SRAM
 * (non-cacheable via the MPU). The extracted luma plane (207,360 bytes) lives
 * in D2 SRAM and is only touched by the CPU.
 */
#include "focus_capture.h"
#include "app_config.h"
#include "bt656_luma.h"
#include "mcal_dcmi.h"
#include "mcal_time.h"
#include "stm32h7xx_hal.h"
#include <string.h>

/* Non-cacheable AXI SRAM (linker .dma_buffer section). */
static uint32_t s_raw[BT656_RAW_WORDS]
  __attribute__((section(".dma_buffer"), aligned(32), used));

/* D2 domain SRAM (linker .luma_buffer section). */
static uint8_t s_luma[BT656_FIELD_WIDTH * BT656_FIELD_HEIGHT]
  __attribute__((section(".luma_buffer"), aligned(32), used));

static volatile bool     s_frame_flag;
static volatile bool     s_error_flag;
static volatile uint32_t s_error_code;

static bool     s_ready;
static uint32_t s_sequence;
static focus_capture_stats_t s_stats;

static void capture_frame_isr(void *ctx)
{
  (void)ctx;
  s_frame_flag = true;
}

static void capture_error_isr(void *ctx, uint32_t error_code)
{
  (void)ctx;
  s_error_code = error_code;
  s_error_flag = true;
}

int focus_capture_init(void)
{
  mcal_dcmi_config_t cfg;

  memset(&cfg, 0, sizeof(cfg));
  cfg.buffer       = s_raw;
  cfg.length_words = BT656_RAW_WORDS;
  cfg.sync_fsc     = BT656_SYNC_FSC;
  cfg.sync_lsc     = BT656_SYNC_LSC;
  cfg.sync_lec     = BT656_SYNC_LEC;
  cfg.sync_fec     = BT656_SYNC_FEC;
  cfg.sync_fsu     = BT656_SYNC_FSC_UNMASK;
  cfg.sync_lsu     = BT656_SYNC_LSC_UNMASK;
  cfg.sync_leu     = BT656_SYNC_LEC_UNMASK;
  cfg.sync_feu     = BT656_SYNC_FEC_UNMASK;
  cfg.pck_rising   = (BT656_PCK_POLARITY_RISING != 0);

  s_frame_flag = false;
  s_error_flag = false;
  s_error_code = 0u;
  s_sequence = 0u;
  memset(&s_stats, 0, sizeof(s_stats));

  mcal_dcmi_set_callbacks(capture_frame_isr, capture_error_isr, NULL);
  if (mcal_dcmi_init(&cfg) != 0)
  {
    return -1;
  }

  s_ready = true;
  return 0;
}

int focus_capture_field(void)
{
  uint32_t start_ms;
  int rc;

  if (!s_ready)
  {
    return -1;
  }

  s_frame_flag = false;
  s_error_flag = false;
  s_error_code = 0u;

  rc = mcal_dcmi_arm();
  if (rc != 0)
  {
    s_stats.errors++;
    s_stats.last_error = rc;
    return -2;
  }

  start_ms = mcal_time_now_ms();
  while ((!s_frame_flag) && (!s_error_flag))
  {
    if ((uint32_t)(mcal_time_now_ms() - start_ms) >= CAPTURE_SIGNAL_TIMEOUT_MS)
    {
      (void)mcal_dcmi_disarm();
      s_stats.timeouts++;
      s_stats.last_error = -3;
      return -3;
    }
    mcal_time_delay_ms(1u);
  }

  if (s_error_flag)
  {
    (void)mcal_dcmi_disarm();
    s_stats.errors++;
    s_stats.last_error = (int32_t)s_error_code;
    return -4;
  }

  /* The DCMI frame interrupt fires at the end of the field; give the DMA
   * FIFO a moment to flush the last words into AXI SRAM. */
  mcal_time_delay_ms(CAPTURE_DMA_DRAIN_MS);
  __DMB();

  rc = mcal_dcmi_disarm();
  if (rc != 0)
  {
    s_stats.errors++;
    s_stats.last_error = rc;
    return -5;
  }

  bt656_extract_luma_field((const uint8_t *)s_raw, s_luma,
                           BT656_FIELD_WIDTH, BT656_FIELD_HEIGHT);

  s_stats.frames_ok++;
  s_sequence++;
  s_stats.last_error = 0;
  return 0;
}

int focus_capture_measure(const focus_roi_t *roi, bool compute_laplacian,
                          focus_capture_result_t *out)
{
  uint32_t t0;
  uint32_t t1;
  uint32_t t2;
  int rc;

  if (out == NULL)
  {
    return -1;
  }
  memset(out, 0, sizeof(*out));

  t0 = mcal_time_now_us();
  rc = focus_capture_field();
  t1 = mcal_time_now_us();
  if (rc != 0)
  {
    return rc;
  }

  focus_metric_compute(s_luma, BT656_FIELD_WIDTH, BT656_FIELD_HEIGHT, roi,
                       compute_laplacian, &out->metric);
  t2 = mcal_time_now_us();

  out->capture_us = t1 - t0;
  out->metric_us = t2 - t1;
  out->sequence = s_sequence;
  return 0;
}

const uint8_t *focus_capture_luma(void)
{
  return s_luma;
}

uint16_t focus_capture_width(void)
{
  return BT656_FIELD_WIDTH;
}

uint16_t focus_capture_height(void)
{
  return BT656_FIELD_HEIGHT;
}

void focus_capture_get_stats(focus_capture_stats_t *out)
{
  if (out != NULL)
  {
    *out = s_stats;
  }
}
