/**
 ******************************************************************************
 * @file    stm32h7xx_hal_conf.h
 * @ingroup core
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
/** @brief Global HAL module switch required by the HAL headers. */
#define HAL_MODULE_ENABLED
/** @brief Enable the Cortex-M7 HAL (SysTick, NVIC, MPU). */
#define HAL_CORTEX_MODULE_ENABLED
/** @brief Enable the DCMI HAL driver. */
#define HAL_DCMI_MODULE_ENABLED
/** @brief Enable the DMA HAL driver (DMA2 Stream 3 for DCMI). */
#define HAL_DMA_MODULE_ENABLED
/** @brief Enable the FLASH HAL driver (wait states). */
#define HAL_FLASH_MODULE_ENABLED
/** @brief Enable the GPIO HAL driver. */
#define HAL_GPIO_MODULE_ENABLED
/** @brief Enable the PWR HAL driver (VOS0, LDO supply). */
#define HAL_PWR_MODULE_ENABLED
/** @brief Enable the RCC HAL driver (PLL1 clock tree). */
#define HAL_RCC_MODULE_ENABLED
/** @brief Enable the UART HAL driver (USART3 VCP). */
#define HAL_UART_MODULE_ENABLED

/* ########################## Oscillator Values adaptation ################### */
#if !defined(HSE_VALUE)
/** @brief External 8 MHz clock provided by the ST-LINK MCO on PH0 (HSE bypass). */
#define HSE_VALUE    (8000000UL)   /*!< 8 MHz crystal X3 on NUCLEO-H753ZI */
#endif
#if !defined(HSE_STARTUP_TIMEOUT)
/** @brief HSE stabilisation timeout in milliseconds (HSE is bypassed here). */
#define HSE_STARTUP_TIMEOUT (100UL)
#endif
#if !defined(CSI_VALUE)
/** @brief CSI oscillator frequency in Hz. */
#define CSI_VALUE    (4000000UL)
#endif
#if !defined(HSI_VALUE)
/** @brief HSI oscillator frequency in Hz. */
#define HSI_VALUE    (64000000UL)
#endif
#if !defined(HSI_DIV_VALUE)
/** @brief HSI division factor used by the kernel clock muxes. */
#define HSI_DIV_VALUE (2UL)
#endif
#if !defined(LSE_VALUE)
/** @brief LSE crystal frequency in Hz (not populated on NUCLEO boards). */
#define LSE_VALUE    (32768UL)
#endif
#if !defined(LSE_STARTUP_TIMEOUT)
/** @brief LSE stabilisation timeout in milliseconds. */
#define LSE_STARTUP_TIMEOUT (5000UL)
#endif
#if !defined(LSI_VALUE)
/** @brief LSI oscillator frequency in Hz. */
#define LSI_VALUE    (32000UL)
#endif
#if !defined(EXTERNAL_CLOCK_VALUE)
/** @brief External I2S/SAI clock value in Hz (unused). */
#define EXTERNAL_CLOCK_VALUE (12288000UL)
#endif

/* ####################### System Configuration ############################## */
/** @brief Nominal supply voltage in millivolts. */
#define VDD_VALUE              (3300UL)
/** @brief SysTick interrupt priority (lowest, 0x0F). */
#define TICK_INT_PRIORITY      (0x0FUL)   /* SysTick lowest priority */
/** @brief Use of an RTOS (0 = bare-metal superloop). */
#define USE_RTOS               0
/** @brief Enable the Cortex-M7 prefetch unit (unused, caches are managed by mcal_mpu). */
#define PREFETCH_ENABLE        1
/** @brief Enable the I-cache during HAL_Init. */
#define INSTRUCTION_CACHE_ENABLE 1
/** @brief Enable the D-cache during HAL_Init. */
#define DATA_CACHE_ENABLE      1

/* ########################## Assert Selection ############################### */
/* #define USE_FULL_ASSERT    1U */

/* ################## Register Callbacks Selection ########################### */
/** @brief 0: HAL DCMI uses the fixed weak callbacks (no runtime registration). */
#define USE_HAL_DCMI_REGISTER_CALLBACKS     0U
/** @brief 0: HAL UART uses the fixed weak callbacks (no runtime registration). */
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
/**
 * @brief HAL assert macro routed to assert_failed() (disabled in this build).
 * @param expr Expression that must evaluate to true.
 */
#define assert_param(expr) ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))
/**
 * @brief User hook invoked when a HAL assert fails (weak symbol, unused).
 * @param file Source file name.
 * @param line Source line number.
 */
void assert_failed(uint8_t *file, uint32_t line);
#else
/**
 * @brief HAL assert macro compiled out when USE_FULL_ASSERT is not defined.
 * @param expr Ignored expression.
 */
#define assert_param(expr) ((void)0U)
#endif

#ifdef __cplusplus
}
#endif
#endif /* STM32H7xx_HAL_CONF_H */
