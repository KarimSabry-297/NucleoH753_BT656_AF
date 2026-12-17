/**
 * @file    mcal_gpio.h
 * @ingroup mcal
 * @brief   MCAL: GPIO helpers on top of the STM32H7 HAL GPIO driver.
 */
#ifndef MCAL_GPIO_H
#define MCAL_GPIO_H

#include <stdbool.h>
#include "stm32h7xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_gpio GPIO
 * @ingroup mcal
 * @brief Small GPIO convenience layer used by the UART, DCMI and LED drivers.
 * @{
 */

/**
 * @brief Enable the bus clock of a GPIO port (A..K).
 * @param port GPIO port base pointer (for example @c GPIOB).
 */
void mcal_gpio_enable_clock(GPIO_TypeDef *port);

/**
 * @brief Configure one or more pins as alternate-function push-pull.
 *
 * Enables the port clock automatically.
 *
 * @param port      GPIO port base pointer.
 * @param pins      Bit mask of pins to configure.
 * @param alternate Alternate-function selector (for example @c GPIO_AF7_USART3).
 * @param pull      Pull configuration (@c GPIO_NOPULL, @c GPIO_PULLUP, ...).
 * @param speed     Output slew/speed setting (@c GPIO_SPEED_FREQ_*).
 */
void mcal_gpio_config_af(GPIO_TypeDef *port, uint32_t pins, uint32_t alternate,
                         uint32_t pull, uint32_t speed);

/**
 * @brief Configure one or more pins as push-pull outputs driven low.
 * @param port GPIO port base pointer.
 * @param pins Bit mask of pins to configure.
 */
void mcal_gpio_config_output(GPIO_TypeDef *port, uint32_t pins);

/**
 * @brief Drive selected output pins to a logic level.
 * @param port  GPIO port base pointer.
 * @param pins  Bit mask of pins to update.
 * @param level true for high, false for low.
 */
void mcal_gpio_write(GPIO_TypeDef *port, uint32_t pins, bool level);

/**
 * @brief Toggle selected output pins.
 * @param port GPIO port base pointer.
 * @param pins Bit mask of pins to toggle.
 */
void mcal_gpio_toggle(GPIO_TypeDef *port, uint32_t pins);

/**
 * @brief Read the input level of selected pins.
 * @param port GPIO port base pointer.
 * @param pins Bit mask of pins to sample.
 * @return true if any selected pin is high.
 */
bool mcal_gpio_read(GPIO_TypeDef *port, uint32_t pins);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_GPIO_H */
