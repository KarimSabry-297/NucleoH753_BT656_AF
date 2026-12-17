/**
 * @file    mcal_time.h
 * @ingroup mcal
 * @brief   MCAL: millisecond (HAL SysTick) and microsecond (DWT) timing.
 */
#ifndef MCAL_TIME_H
#define MCAL_TIME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_time Timebase
 * @ingroup mcal
 * @brief Millisecond SysTick timebase and cycle-accurate DWT microsecond timer.
 * @{
 */

/** @brief Enable the DWT cycle counter (call once after clock setup). */
void mcal_time_init(void);

/** @brief Read the free-running SysTick millisecond counter. @return ms since boot. */
uint32_t mcal_time_now_ms(void);

/**
 * @brief Blocking delay using the HAL SysTick tick.
 * @param ms Delay in milliseconds.
 */
void mcal_time_delay_ms(uint32_t ms);

/**
 * @brief Blocking busy-wait delay derived from the DWT cycle counter.
 * @param us Delay in microseconds.
 */
void mcal_time_delay_us(uint32_t us);

/** @brief Read the DWT cycle counter converted to microseconds. @return us counter. */
uint32_t mcal_time_now_us(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_TIME_H */
