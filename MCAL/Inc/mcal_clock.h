/**
 * @file    mcal_clock.h
 * @ingroup mcal
 * @brief   MCAL: system clock tree configuration (HSE 8 MHz -> 480 MHz).
 */
#ifndef MCAL_CLOCK_H
#define MCAL_CLOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_clock Clock tree
 * @ingroup mcal
 * @brief VOS0, Flash latency and PLL1 setup for the 480 MHz STM32H753 core.
 * @{
 */

/**
 * @brief Configure VOS0, flash latency and PLL1 from the 8 MHz HSE clock.
 * @return 0 on success, negative on failure.
 *
 * Tree: HSE 8 MHz / M=1 -> 8 MHz PLL input (range 8-16 MHz)
 *       x N=60 -> VCO 480 MHz (wide range) -> P=1 -> SYSCLK 480 MHz
 *       Q=2 -> 240 MHz, R=2 -> 240 MHz
 *       HCLK = SYSCLK/2 = 240 MHz, APB1/2/3/4 = HCLK/2 = 120 MHz.
 *
 * The NUCLEO-H753ZI receives its 8 MHz HSE from the ST-LINK MCO on PH0, so
 * the oscillator is configured for @c RCC_HSE_BYPASS rather than a crystal.
 *
 * @note Call after HAL_Init() and before depending on SystemCoreClock.
 * @see mcal_mpu_init()
 */
int mcal_clock_init(void);

/**
 * @brief Read the current core clock frequency.
 * @return Current SYSCLK in Hz (from @c SystemCoreClock).
 */
uint32_t mcal_clock_get_core_hz(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_CLOCK_H */
