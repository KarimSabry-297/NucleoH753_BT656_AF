/**
 * @file    bsp_led.h
 * @brief   ECUAL: NUCLEO-H753ZI user LEDs (LD1 green PB0, LD2 blue PB7,
 *          LD3 red PB14, all active high).
 */
#ifndef BSP_LED_H
#define BSP_LED_H

#include <stdbool.h>

typedef enum
{
  BSP_LED_GREEN = 0,
  BSP_LED_BLUE  = 1,
  BSP_LED_RED   = 2
} bsp_led_t;

/** Configure the three user LEDs as push-pull outputs, all off. */
void bsp_led_init(void);

/** Switch one LED on or off. */
void bsp_led_set(bsp_led_t led, bool on);

/** Toggle one LED. */
void bsp_led_toggle(bsp_led_t led);

/** Switch all LEDs off. */
void bsp_led_all_off(void);

#endif /* BSP_LED_H */
