/**
 * @file    mcal_dcmi.c
 * @ingroup mcal_dcmi
 * @brief   MCAL: DCMI + DMA2 Stream3 snapshot capture in embedded-sync BT.656.
 *
 * DCMI embedded-sync mode 1 (ITU-R BT.656 compatible), 8-bit data:
 *   FSC=FEC=0xFF (frame start disabled, all unused codes = frame end),
 *   LSC=0x80 (SAV active), LEC=0x9D (EAV active),
 *   unmask 0xB8 accepts both fields (F bit and F-dependent protection bits
 *   are ignored, V=0 / H / P3 are still compared).
 *
 * Raw data is packed little-endian into 32-bit DMA words:
 *   byte 0 = Cb, byte 1 = Y, byte 2 = Cr, byte 3 = Y ...
 */
#include "mcal_dcmi.h"
#include "mcal_gpio.h"
#include "stm32h7xx_hal.h"
#include <string.h>

/** @brief NVIC priority of the DCMI interrupt. */
#define DCMI_IRQ_PRIORITY   5u
/** @brief NVIC priority of DMA2 Stream3 IRQ; same as DCMI to avoid HAL lock preemption. */
#define DCMI_DMA_IRQ_PRIO   5u

static DCMI_HandleTypeDef s_hdcmi;
static DMA_HandleTypeDef  s_hdma;
static uint32_t          *s_buffer;
static uint32_t           s_length_words;
static bool               s_initialized;

static mcal_dcmi_frame_cb_t s_frame_cb;
static mcal_dcmi_error_cb_t s_error_cb;
static void                *s_cb_ctx;

static void dcmi_gpio_init(void)
{
  /* DCMI data bus + pixel clock, AF13.
   * D0=PC6, D1=PC7, D2=PC8, D3=PC9, D4=PC11,
   * D5=PB6, D6=PB8, D7=PB9, PIXCLK=PA6.
   * HSYNC/VSYNC are not used in embedded-sync mode.
   * Note: PB7 (blue LED) is intentionally NOT used as VSYNC. */
  mcal_gpio_config_af(GPIOA, GPIO_PIN_6,
                      GPIO_AF13_DCMI, GPIO_PULLUP, GPIO_SPEED_FREQ_VERY_HIGH);
  mcal_gpio_config_af(GPIOB, GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_9,
                      GPIO_AF13_DCMI, GPIO_PULLUP, GPIO_SPEED_FREQ_VERY_HIGH);
  mcal_gpio_config_af(GPIOC, GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 |
                             GPIO_PIN_9 | GPIO_PIN_11,
                      GPIO_AF13_DCMI, GPIO_PULLUP, GPIO_SPEED_FREQ_VERY_HIGH);
}

/**
 * @brief HAL DCMI MSP init callback: clocks, DCMI GPIOs, DMA2 Stream3 and NVIC.
 * @param hdcmi HAL DCMI handle being initialised.
 */
void HAL_DCMI_MspInit(DCMI_HandleTypeDef *hdcmi)
{
  if (hdcmi->Instance == DCMI)
  {
    __HAL_RCC_DCMI_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();
    dcmi_gpio_init();

    memset(&s_hdma, 0, sizeof(s_hdma));
    s_hdma.Instance                 = DMA2_Stream3;
    s_hdma.Init.Request             = DMA_REQUEST_DCMI;
    s_hdma.Init.Direction           = DMA_PERIPH_TO_MEMORY;
    s_hdma.Init.PeriphInc           = DMA_PINC_DISABLE;
    s_hdma.Init.MemInc              = DMA_MINC_ENABLE;
    s_hdma.Init.PeriphDataAlignment = DMA_PDATAALIGN_WORD;
    s_hdma.Init.MemDataAlignment    = DMA_MDATAALIGN_WORD;
    s_hdma.Init.Mode                = DMA_NORMAL;
    s_hdma.Init.Priority            = DMA_PRIORITY_HIGH;
    s_hdma.Init.FIFOMode            = DMA_FIFOMODE_ENABLE;
    s_hdma.Init.FIFOThreshold       = DMA_FIFO_THRESHOLD_FULL;
    s_hdma.Init.MemBurst            = DMA_MBURST_SINGLE;
    s_hdma.Init.PeriphBurst         = DMA_PBURST_SINGLE;
    if (HAL_DMA_Init(&s_hdma) != HAL_OK)
    {
      /* Configuration error: caller observes failure through HAL_DCMI_Init/arm */
    }

    __HAL_LINKDMA(hdcmi, DMA_Handle, s_hdma);

    HAL_NVIC_SetPriority(DCMI_IRQn, DCMI_IRQ_PRIORITY, 0);
    HAL_NVIC_EnableIRQ(DCMI_IRQn);
    HAL_NVIC_SetPriority(DMA2_Stream3_IRQn, DCMI_DMA_IRQ_PRIO, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream3_IRQn);
  }
}

/**
 * @brief HAL DCMI MSP de-init callback: disables IRQs, DMA and the DCMI clock.
 * @param hdcmi HAL DCMI handle being de-initialised.
 */
void HAL_DCMI_MspDeInit(DCMI_HandleTypeDef *hdcmi)
{
  if (hdcmi->Instance == DCMI)
  {
    HAL_NVIC_DisableIRQ(DCMI_IRQn);
    HAL_NVIC_DisableIRQ(DMA2_Stream3_IRQn);
    HAL_DMA_DeInit(hdcmi->DMA_Handle);
    __HAL_RCC_DCMI_CLK_DISABLE();
  }
}

/**
 * @brief HAL DCMI frame callback: dispatch to the registered app callback.
 * @param hdcmi HAL DCMI handle (unused).
 */
void HAL_DCMI_FrameEventCallback(DCMI_HandleTypeDef *hdcmi)
{
  (void)hdcmi;
  if (s_frame_cb != NULL)
  {
    s_frame_cb(s_cb_ctx);
  }
}

/**
 * @brief HAL DCMI error callback: forward the HAL error code to the app callback.
 * @param hdcmi HAL DCMI handle carrying the error code.
 */
void HAL_DCMI_ErrorCallback(DCMI_HandleTypeDef *hdcmi)
{
  uint32_t code = (hdcmi != NULL) ? hdcmi->ErrorCode : 0u;
  if (s_error_cb != NULL)
  {
    s_error_cb(s_cb_ctx, code);
  }
}

void mcal_dcmi_set_callbacks(mcal_dcmi_frame_cb_t frame_cb,
                             mcal_dcmi_error_cb_t error_cb,
                             void *ctx)
{
  s_frame_cb = frame_cb;
  s_error_cb = error_cb;
  s_cb_ctx = ctx;
}

int mcal_dcmi_init(const mcal_dcmi_config_t *cfg)
{
  DCMI_SyncUnmaskTypeDef unmask;

  if ((cfg == NULL) || (cfg->buffer == NULL) || (cfg->length_words == 0u))
  {
    return -1;
  }

  s_buffer = cfg->buffer;
  s_length_words = cfg->length_words;

  memset(&s_hdcmi, 0, sizeof(s_hdcmi));
  s_hdcmi.Instance = DCMI;
  /* Embedded sync */
  s_hdcmi.Init.SynchroMode       = DCMI_SYNCHRO_EMBEDDED;
  s_hdcmi.Init.PCKPolarity       = cfg->pck_rising ? DCMI_PCKPOLARITY_RISING
                                                   : DCMI_PCKPOLARITY_FALLING;
  s_hdcmi.Init.VSPolarity        = DCMI_VSPOLARITY_LOW;  /* ignored in embedded sync */
  s_hdcmi.Init.HSPolarity        = DCMI_HSPOLARITY_LOW;  /* ignored in embedded sync */
  s_hdcmi.Init.CaptureRate       = DCMI_CR_ALL_FRAME;
  s_hdcmi.Init.ExtendedDataMode  = DCMI_EXTEND_DATA_8B;  /* mandatory for embedded sync */
  s_hdcmi.Init.JPEGMode          = DCMI_JPEG_DISABLE;
  s_hdcmi.Init.ByteSelectMode    = DCMI_BSM_ALL;
  s_hdcmi.Init.ByteSelectStart   = DCMI_OEBS_ODD;
  s_hdcmi.Init.LineSelectMode    = DCMI_LSM_ALL;
  s_hdcmi.Init.LineSelectStart   = DCMI_OELS_ODD;
  s_hdcmi.Init.SyncroCode.FrameStartCode = cfg->sync_fsc;
  s_hdcmi.Init.SyncroCode.LineStartCode  = cfg->sync_lsc;
  s_hdcmi.Init.SyncroCode.LineEndCode    = cfg->sync_lec;
  s_hdcmi.Init.SyncroCode.FrameEndCode   = cfg->sync_fec;

  if (HAL_DCMI_Init(&s_hdcmi) != HAL_OK)
  {
    return -2;
  }

  /* HAL_DCMI_Init only writes ESCR; ESUR must be programmed explicitly. */
  unmask.FrameStartUnmask = cfg->sync_fsu;
  unmask.LineStartUnmask  = cfg->sync_lsu;
  unmask.LineEndUnmask    = cfg->sync_leu;
  unmask.FrameEndUnmask   = cfg->sync_feu;
  if (HAL_DCMI_ConfigSyncUnmask(&s_hdcmi, &unmask) != HAL_OK)
  {
    return -3;
  }

  /* Embedded sync: LINE and VSYNC interrupts are not useful (and LINE would
   * fire on every line). Keep only ERR / OVR enabled. FRAME is enabled by the
   * HAL when the last DMA buffer half completes. */
  __HAL_DCMI_DISABLE_IT(&s_hdcmi, DCMI_IT_LINE | DCMI_IT_VSYNC);
  __HAL_DCMI_ENABLE_IT(&s_hdcmi, DCMI_IT_ERR | DCMI_IT_OVR);

  /* Clear any stale flags from the init sequence. */
  __HAL_DCMI_CLEAR_FLAG(&s_hdcmi, DCMI_FLAG_ERRRI | DCMI_FLAG_OVRRI |
                                  DCMI_FLAG_FRAMERI | DCMI_FLAG_LINERI |
                                  DCMI_FLAG_VSYNCRI);

  s_initialized = true;
  return 0;
}

int mcal_dcmi_arm(void)
{
  HAL_StatusTypeDef status;

  if (!s_initialized)
  {
    return -1;
  }

  /* Clean up any previous session so the HAL DCMI/DMA state machines are in
   * a known state (HAL_DCMI_Stop tolerates an already-idle DMA). */
  if ((s_hdcmi.State != HAL_DCMI_STATE_READY) ||
      (s_hdma.State != HAL_DMA_STATE_READY) ||
      mcal_dcmi_dma_active())
  {
    (void)HAL_DCMI_Stop(&s_hdcmi);
  }
  __HAL_DCMI_CLEAR_FLAG(&s_hdcmi, DCMI_FLAG_ERRRI | DCMI_FLAG_OVRRI |
                                  DCMI_FLAG_FRAMERI | DCMI_FLAG_LINERI |
                                  DCMI_FLAG_VSYNCRI);

  status = HAL_DCMI_Start_DMA(&s_hdcmi, DCMI_MODE_SNAPSHOT,
                              (uint32_t)(uintptr_t)s_buffer, s_length_words);
  if (status != HAL_OK)
  {
    return -2;
  }

  /* FRAME is enabled by HAL near the end of the DMA transfer; re-enable the
   * error interrupts that HAL may have disabled on the previous frame. */
  __HAL_DCMI_DISABLE_IT(&s_hdcmi, DCMI_IT_LINE | DCMI_IT_VSYNC);
  __HAL_DCMI_ENABLE_IT(&s_hdcmi, DCMI_IT_ERR | DCMI_IT_OVR);
  return 0;
}

int mcal_dcmi_disarm(void)
{
  HAL_StatusTypeDef status;

  if (!s_initialized)
  {
    return -1;
  }
  status = HAL_DCMI_Stop(&s_hdcmi);
  __HAL_DCMI_DISABLE_IT(&s_hdcmi, DCMI_IT_FRAME);
  return (status == HAL_OK) ? 0 : -2;
}

bool mcal_dcmi_dma_active(void)
{
  return (s_hdma.Instance != NULL) &&
         ((((DMA_Stream_TypeDef *)s_hdma.Instance)->CR & DMA_SxCR_EN) != 0u);
}

bool mcal_dcmi_dma_error_flag(void)
{
  if (s_hdma.Instance == NULL)
  {
    return false;
  }
  return (__HAL_DMA_GET_FLAG(&s_hdma, DMA_FLAG_TEIF3_7) != 0U);
}

uint32_t mcal_dcmi_hal_state(void)
{
  return (uint32_t)s_hdcmi.State;
}

void mcal_dcmi_irq_handler(void)
{
  HAL_DCMI_IRQHandler(&s_hdcmi);
}

void mcal_dcmi_dma_irq_handler(void)
{
  HAL_DMA_IRQHandler(&s_hdma);
}
