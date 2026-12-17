/**
 * @file    mcal_time.h
 * @brief   MCAL: millisecond (HAL SysTick) and microsecond (DWT) timing.
 */
#ifndef MCAL_TIME_H
#define MCAL_TIME_H

#include <stdint.h>

/** Enable the DWT cycle counter (call once after clock setup). */
void mcal_time_init(void);

/** @return free-running millisecond counter (wraps after ~49.7 days). */
uint32_t mcal_time_now_ms(void);

/** Blocking delay in milliseconds (uses HAL_Delay / SysTick). */
void mcal_time_delay_ms(uint32_t ms);

/** Blocking delay in microseconds (uses DWT cycle counter). */
void mcal_time_delay_us(uint32_t us);

/** @return microsecond timestamp from the DWT cycle counter (wraps ~8.9 s). */
uint32_t mcal_time_now_us(void);

#endif /* MCAL_TIME_H */
