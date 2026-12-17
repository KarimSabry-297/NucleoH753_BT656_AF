/**
 * @file    mcal_time.c
 * @ingroup mcal_time
 * @brief   MCAL: millisecond (HAL SysTick) and microsecond (DWT) timing.
 */
#include "mcal_time.h"
#include "stm32h7xx_hal.h"

void mcal_time_init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->LAR = 0xC5ACCE55U;
  DWT->CYCCNT = 0u;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t mcal_time_now_ms(void)
{
  return HAL_GetTick();
}

void mcal_time_delay_ms(uint32_t ms)
{
  HAL_Delay(ms);
}

void mcal_time_delay_us(uint32_t us)
{
  uint32_t cycles_per_us = SystemCoreClock / 1000000u;
  uint32_t start;
  uint32_t target;

  if (cycles_per_us == 0u)
  {
    return;
  }
  start = DWT->CYCCNT;
  target = us * cycles_per_us;
  while ((uint32_t)(DWT->CYCCNT - start) < target)
  {
    /* busy wait */
  }
}

uint32_t mcal_time_now_us(void)
{
  uint32_t cycles_per_us = SystemCoreClock / 1000000u;

  if (cycles_per_us == 0u)
  {
    return 0u;
  }
  return DWT->CYCCNT / cycles_per_us;
}
