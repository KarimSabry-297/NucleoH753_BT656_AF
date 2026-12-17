/**
 * @file    mcal_gpio.c
 * @ingroup mcal_gpio
 * @brief   MCAL: GPIO helpers on top of the STM32H7 HAL GPIO driver.
 */
#include "mcal_gpio.h"

void mcal_gpio_enable_clock(GPIO_TypeDef *port)
{
  if (port == GPIOA)      { __HAL_RCC_GPIOA_CLK_ENABLE(); }
  else if (port == GPIOB) { __HAL_RCC_GPIOB_CLK_ENABLE(); }
  else if (port == GPIOC) { __HAL_RCC_GPIOC_CLK_ENABLE(); }
  else if (port == GPIOD) { __HAL_RCC_GPIOD_CLK_ENABLE(); }
  else if (port == GPIOE) { __HAL_RCC_GPIOE_CLK_ENABLE(); }
  else if (port == GPIOF) { __HAL_RCC_GPIOF_CLK_ENABLE(); }
  else if (port == GPIOG) { __HAL_RCC_GPIOG_CLK_ENABLE(); }
  else if (port == GPIOH) { __HAL_RCC_GPIOH_CLK_ENABLE(); }
  else if (port == GPIOI) { __HAL_RCC_GPIOI_CLK_ENABLE(); }
  else if (port == GPIOJ) { __HAL_RCC_GPIOJ_CLK_ENABLE(); }
  else if (port == GPIOK) { __HAL_RCC_GPIOK_CLK_ENABLE(); }
  else { /* invalid port */ }
}

void mcal_gpio_config_af(GPIO_TypeDef *port, uint32_t pins, uint32_t alternate,
                         uint32_t pull, uint32_t speed)
{
  GPIO_InitTypeDef init = {0};

  mcal_gpio_enable_clock(port);
  init.Pin       = pins;
  init.Mode      = GPIO_MODE_AF_PP;
  init.Pull      = pull;
  init.Speed     = speed;
  init.Alternate = alternate;
  HAL_GPIO_Init(port, &init);
}

void mcal_gpio_config_output(GPIO_TypeDef *port, uint32_t pins)
{
  GPIO_InitTypeDef init = {0};

  mcal_gpio_enable_clock(port);
  init.Pin   = pins;
  init.Mode  = GPIO_MODE_OUTPUT_PP;
  init.Pull  = GPIO_NOPULL;
  init.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(port, &init);
  HAL_GPIO_WritePin(port, pins, GPIO_PIN_RESET);
}

void mcal_gpio_write(GPIO_TypeDef *port, uint32_t pins, bool level)
{
  HAL_GPIO_WritePin(port, pins, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

void mcal_gpio_toggle(GPIO_TypeDef *port, uint32_t pins)
{
  HAL_GPIO_TogglePin(port, pins);
}

bool mcal_gpio_read(GPIO_TypeDef *port, uint32_t pins)
{
  return HAL_GPIO_ReadPin(port, pins) == GPIO_PIN_SET;
}
