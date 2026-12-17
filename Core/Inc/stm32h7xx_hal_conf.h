/**
 ******************************************************************************
 * @file    stm32h7xx_hal_conf.h
 * @brief   HAL configuration for the NUCLEO-H753ZI BT.656 autofocus project.
 *
 * Only the HAL modules actually used by the layering are enabled:
 *   MCAL    : RCC, FLASH, GPIO, DMA, DCMI, UART, PWR, CORTEX
 ******************************************************************************
 */

#ifndef STM32H7xx_HAL_CONF_H
#define STM32H7xx_HAL_CONF_H

#ifdef __cplusplus
extern "C" {
#endif

/* ########################## Module Selection ############################## */
#define HAL_MODULE_ENABLED
#define HAL_CORTEX_MODULE_ENABLED
#define HAL_DCMI_MODULE_ENABLED
#define HAL_DMA_MODULE_ENABLED
#define HAL_FLASH_MODULE_ENABLED
#define HAL_GPIO_MODULE_ENABLED
#define HAL_PWR_MODULE_ENABLED
#define HAL_RCC_MODULE_ENABLED
#define HAL_UART_MODULE_ENABLED

/* ########################## Oscillator Values adaptation ################### */
#if !defined(HSE_VALUE)
#define HSE_VALUE    (8000000UL)   /*!< 8 MHz crystal X3 on NUCLEO-H753ZI */
#endif
#if !defined(HSE_STARTUP_TIMEOUT)
#define HSE_STARTUP_TIMEOUT (100UL)
#endif
#if !defined(CSI_VALUE)
#define CSI_VALUE    (4000000UL)
#endif
#if !defined(HSI_VALUE)
#define HSI_VALUE    (64000000UL)
#endif
#if !defined(HSI_DIV_VALUE)
#define HSI_DIV_VALUE (2UL)
#endif
#if !defined(LSE_VALUE)
#define LSE_VALUE    (32768UL)
#endif
#if !defined(LSE_STARTUP_TIMEOUT)
#define LSE_STARTUP_TIMEOUT (5000UL)
#endif
#if !defined(LSI_VALUE)
#define LSI_VALUE    (32000UL)
#endif
#if !defined(EXTERNAL_CLOCK_VALUE)
#define EXTERNAL_CLOCK_VALUE (12288000UL)
#endif

/* ####################### System Configuration ############################## */
#define VDD_VALUE              (3300UL)
#define TICK_INT_PRIORITY      (0x0FUL)   /* SysTick lowest priority */
#define USE_RTOS               0
#define PREFETCH_ENABLE        1
#define INSTRUCTION_CACHE_ENABLE 1
#define DATA_CACHE_ENABLE      1

/* ########################## Assert Selection ############################### */
/* #define USE_FULL_ASSERT    1U */

/* ################## Register Callbacks Selection ########################### */
#define USE_HAL_DCMI_REGISTER_CALLBACKS     0U
#define USE_HAL_UART_REGISTER_CALLBACKS     0U

/* ########################## Includes ###################################### */
#ifdef HAL_RCC_MODULE_ENABLED
#include "stm32h7xx_hal_rcc.h"
#endif
#ifdef HAL_GPIO_MODULE_ENABLED
#include "stm32h7xx_hal_gpio.h"
#endif
#ifdef HAL_DMA_MODULE_ENABLED
#include "stm32h7xx_hal_dma.h"
#endif
#ifdef HAL_CORTEX_MODULE_ENABLED
#include "stm32h7xx_hal_cortex.h"
#endif
#ifdef HAL_FLASH_MODULE_ENABLED
#include "stm32h7xx_hal_flash.h"
#endif
#ifdef HAL_PWR_MODULE_ENABLED
#include "stm32h7xx_hal_pwr.h"
#endif
#ifdef HAL_DCMI_MODULE_ENABLED
#include "stm32h7xx_hal_dcmi.h"
#endif
#ifdef HAL_UART_MODULE_ENABLED
#include "stm32h7xx_hal_uart.h"
#endif

/* ########################## Assert macro ################################## */
#ifdef USE_FULL_ASSERT
#define assert_param(expr) ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))
void assert_failed(uint8_t *file, uint32_t line);
#else
#define assert_param(expr) ((void)0U)
#endif

#ifdef __cplusplus
}
#endif
#endif /* STM32H7xx_HAL_CONF_H */
