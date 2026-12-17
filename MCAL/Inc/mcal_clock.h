/**
 * @file    mcal_clock.h
 * @brief   MCAL: system clock tree configuration (HSE 8 MHz -> 480 MHz).
 */
#ifndef MCAL_CLOCK_H
#define MCAL_CLOCK_H

#include <stdint.h>

/**
 * @brief Configure VOS0, flash latency and PLL1 from the 8 MHz HSE crystal.
 * @return 0 on success, negative on failure.
 *
 * Tree: HSE 8 MHz / M=1 -> 8 MHz PLL input (range 8-16 MHz)
 *       x N=60 -> VCO 480 MHz (wide range) -> P=1 -> SYSCLK 480 MHz
 *       Q=2 -> 240 MHz, R=2 -> 240 MHz
 *       HCLK = SYSCLK/2 = 240 MHz, APB1/2/3/4 = HCLK/2 = 120 MHz.
 */
int mcal_clock_init(void);

/** @return current Core clock in Hz (from SystemCoreClock). */
uint32_t mcal_clock_get_core_hz(void);

#endif /* MCAL_CLOCK_H */
