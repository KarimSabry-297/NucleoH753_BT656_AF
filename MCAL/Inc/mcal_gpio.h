/**
 * @file    mcal_gpio.h
 * @brief   MCAL: GPIO helpers on top of the STM32H7 HAL GPIO driver.
 */
#ifndef MCAL_GPIO_H
#define MCAL_GPIO_H

#include <stdbool.h>
#include "stm32h7xx_hal.h"

/** Enable the bus clock of the GPIO port (A..K). */
void mcal_gpio_enable_clock(GPIO_TypeDef *port);

/** Configure one or more pins as alternate function push-pull. */
void mcal_gpio_config_af(GPIO_TypeDef *port, uint32_t pins, uint32_t alternate,
                         uint32_t pull, uint32_t speed);

/** Configure one or more pins as push-pull outputs (initial low). */
void mcal_gpio_config_output(GPIO_TypeDef *port, uint32_t pins);

void mcal_gpio_write(GPIO_TypeDef *port, uint32_t pins, bool level);
void mcal_gpio_toggle(GPIO_TypeDef *port, uint32_t pins);
bool mcal_gpio_read(GPIO_TypeDef *port, uint32_t pins);

#endif /* MCAL_GPIO_H */
