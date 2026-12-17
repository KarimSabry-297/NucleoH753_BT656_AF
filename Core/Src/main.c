/**
 * @file    main.c
 * @ingroup core
 * @brief   NUCLEO-H753ZI BT.656 focus / autofocus firmware entry point.
 *
 * Initialisation order matters on the H7:
 *   1. MPU: mark AXI SRAM non-cacheable before the D-cache is switched on.
 *   2. HAL_Init (SysTick at the reset clock, 64 MHz HSI).
 *   3. Clock tree: HSE 8 MHz -> PLL1 -> 480 MHz, VOS0, Flash latency 4.
 *   4. DWT microsecond timebase.
 *   5. D2 SRAM clocks (luma buffer) and caches.
 *   6. Application layers.
 */
#include "app.h"
#include "app_config.h"
#include "mcal_clock.h"
#include "mcal_mpu.h"
#include "mcal_time.h"
#include "stm32h7xx_hal.h"

static void fatal_loop(void);

/**
 * @brief Firmware reset entry point.
 *
 * Configures the MPU, HAL, 480 MHz clock tree, DWT timer and caches, then
 * hands control to @ref app_init and @ref app_run. Never returns in normal
 * operation.
 *
 * @return 0 only if @ref app_run unexpectedly returns.
 */
int main(void)
{
  /* 1. MPU first: the DCMI writes the raw field into AXI SRAM. */
  mcal_mpu_init();

  /* 2. HAL, SysTick at the current (HSI) clock. */
  if (HAL_Init() != HAL_OK)
  {
    fatal_loop();
  }

  /* 3. 480 MHz core clock, 240 MHz HCLK, 120 MHz APB1..4. */
  if (mcal_clock_init() != 0)
  {
    fatal_loop();
  }

  /* 4. DWT-based microsecond timestamps. */
  mcal_time_init();

  /* 5. D2 SRAM is clock-gated by default; the luma buffer lives there. */
  __HAL_RCC_D2SRAM1_CLK_ENABLE();
  __HAL_RCC_D2SRAM2_CLK_ENABLE();
  __HAL_RCC_D2SRAM3_CLK_ENABLE();

  /* MPU is configured, so the caches can be enabled safely. */
  mcal_cache_enable();

  /* 6. Application. */
  (void)app_init();
  app_run();

  return 0;
}

static void fatal_loop(void)
{
  /* Clock or HAL bring-up failed before the console exists. */
  for (;;)
  {
    __NOP();
  }
}
