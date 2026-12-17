/**
 * @file    bsp_led.c
 * @ingroup bsp_led
 * @brief   ECUAL: NUCLEO-H753ZI user LEDs.
 *
 * PB7 (LD2 blue) is also the DCMI_VSYNC alternate function on the H753, but
 * the capture path uses embedded sync and never configures PB7 as AF, so the
 * LED remains usable.
 */
#include "bsp_led.h"
#include "app_config.h"
#include "mcal_gpio.h"

void bsp_led_init(void)
{
  mcal_gpio_config_output(BSP_LED_GREEN_PORT, BSP_LED_GREEN_PIN);
  mcal_gpio_config_output(BSP_LED_BLUE_PORT, BSP_LED_BLUE_PIN);
  mcal_gpio_config_output(BSP_LED_RED_PORT, BSP_LED_RED_PIN);
  bsp_led_all_off();
}

void bsp_led_set(bsp_led_t led, bool on)
{
  switch (led)
  {
    case BSP_LED_GREEN:
      mcal_gpio_write(BSP_LED_GREEN_PORT, BSP_LED_GREEN_PIN, on);
      break;
    case BSP_LED_BLUE:
      mcal_gpio_write(BSP_LED_BLUE_PORT, BSP_LED_BLUE_PIN, on);
      break;
    case BSP_LED_RED:
      mcal_gpio_write(BSP_LED_RED_PORT, BSP_LED_RED_PIN, on);
      break;
    default:
      break;
  }
}

void bsp_led_toggle(bsp_led_t led)
{
  switch (led)
  {
    case BSP_LED_GREEN:
      mcal_gpio_toggle(BSP_LED_GREEN_PORT, BSP_LED_GREEN_PIN);
      break;
    case BSP_LED_BLUE:
      mcal_gpio_toggle(BSP_LED_BLUE_PORT, BSP_LED_BLUE_PIN);
      break;
    case BSP_LED_RED:
      mcal_gpio_toggle(BSP_LED_RED_PORT, BSP_LED_RED_PIN);
      break;
    default:
      break;
  }
}

void bsp_led_all_off(void)
{
  bsp_led_set(BSP_LED_GREEN, false);
  bsp_led_set(BSP_LED_BLUE, false);
  bsp_led_set(BSP_LED_RED, false);
}
