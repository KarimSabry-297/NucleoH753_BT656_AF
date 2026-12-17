/**
 * @file    bsp_led.h
 * @ingroup ecual
 * @brief   ECUAL: NUCLEO-H753ZI user LEDs (LD1 green PB0, LD2 blue PB7,
 *          LD3 red PB14, all active high).
 */
#ifndef BSP_LED_H
#define BSP_LED_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup bsp_led User LEDs
 * @ingroup ecual
 * @brief Access to the three on-board NUCLEO LEDs.
 * @{
 */

/** @brief On-board user LEDs on the NUCLEO-H753ZI. */
typedef enum
{
  BSP_LED_GREEN = 0,  /**< LD1, green, PB0 (heartbeat in the main loop) */
  BSP_LED_BLUE  = 1,  /**< LD2, blue, PB7 (on while an AF sweep is active) */
  BSP_LED_RED   = 2   /**< LD3, red, PB14 (error indicator) */
} bsp_led_t;

/** @brief Configure the three user LEDs as push-pull outputs, all off. */
void bsp_led_init(void);

/**
 * @brief Switch one LED on or off.
 * @param led LED selector.
 * @param on  true to light the LED, false to turn it off.
 */
void bsp_led_set(bsp_led_t led, bool on);

/**
 * @brief Toggle one LED.
 * @param led LED selector.
 */
void bsp_led_toggle(bsp_led_t led);

/** @brief Switch all user LEDs off. */
void bsp_led_all_off(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* BSP_LED_H */
