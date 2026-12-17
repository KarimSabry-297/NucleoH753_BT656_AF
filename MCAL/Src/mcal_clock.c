/**
 * @file    mcal_clock.c
 * @ingroup mcal_clock
 * @brief   MCAL: system clock tree configuration for NUCLEO-H753ZI.
 *
 * Nucleo-H753ZI (MB1137) does not populate an HSE crystal: PH0/OSC_IN is
 * driven by the ST-LINK 8 MHz MCO output. HSE must therefore be configured as
 * an external clock (bypass), not as a crystal oscillator.
 */
#include "mcal_clock.h"
#include "stm32h7xx_hal.h"

int mcal_clock_init(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};

  /* SYSCFG clock is needed to enter VOS0 (overdrive). PWR has no gate on H7. */
  __HAL_RCC_SYSCFG_CLK_ENABLE();

  /* LDO supply and voltage scale 0 are required to reach 480 MHz. */
  if (HAL_PWREx_ConfigSupply(PWR_LDO_SUPPLY) != HAL_OK)
  {
    /* The supply configuration may already be locked to LDO by the board /
     * option bytes; accept that case, reject anything else. */
    if (HAL_PWREx_GetSupplyConfig() != PWR_LDO_SUPPLY)
    {
      return -1;
    }
  }

  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE0);
  while (__HAL_PWR_GET_FLAG(PWR_FLAG_VOSRDY) == 0U)
  {
    /* wait for VOS0 */
  }

  /* Flash programming delay for the 225-240 MHz AXI clock range.
   * Read latency (FLASH_LATENCY_4) is programmed by HAL_RCC_ClockConfig. */
  __HAL_FLASH_SET_PROGRAM_DELAY(FLASH_PROGRAMMING_DELAY_2);

  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState       = RCC_HSE_BYPASS;   /* 8 MHz from ST-LINK MCO on PH0 */
  osc.HSIState       = RCC_HSI_OFF;
  osc.CSIState       = RCC_CSI_OFF;
  osc.PLL.PLLState   = RCC_PLL_ON;
  osc.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLM       = 1;
  osc.PLL.PLLN       = 60;
  osc.PLL.PLLP       = 1;
  osc.PLL.PLLQ       = 2;
  osc.PLL.PLLR       = 2;
  osc.PLL.PLLFRACN   = 0;
  osc.PLL.PLLRGE     = RCC_PLL1VCIRANGE_3;  /* 8-16 MHz PLL input */
  osc.PLL.PLLVCOSEL  = RCC_PLL1VCOWIDE;     /* 192-836 MHz VCO */
  if (HAL_RCC_OscConfig(&osc) != HAL_OK)
  {
    return -2;
  }

  clk.ClockType      = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                       RCC_CLOCKTYPE_D1PCLK1 | RCC_CLOCKTYPE_PCLK1 |
                       RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_D3PCLK1;
  clk.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  clk.SYSCLKDivider  = RCC_SYSCLK_DIV1;
  clk.AHBCLKDivider  = RCC_HCLK_DIV2;
  clk.APB3CLKDivider = RCC_APB3_DIV2;
  clk.APB1CLKDivider = RCC_APB1_DIV2;
  clk.APB2CLKDivider = RCC_APB2_DIV2;
  clk.APB4CLKDivider = RCC_APB4_DIV2;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_4) != HAL_OK)
  {
    return -3;
  }

  return 0;
}

uint32_t mcal_clock_get_core_hz(void)
{
  return SystemCoreClock;
}
