/**
 * @file    stm32h7xx_it.c
 * @ingroup core
 * @brief   Cortex-M7 and peripheral interrupt handlers.
 *
 * Only the interrupts used by this firmware are implemented; all other
 * vectors fall back to the weak Default_Handler in the startup file.
 */
#include "stm32h7xx_hal.h"
#include "mcal_dcmi.h"
#include "mcal_uart.h"

/** @addtogroup core
 *  @{
 */

/* ------------------------------------------------------------------------- */
/* Cortex-M7 exceptions                                                      */
/* ------------------------------------------------------------------------- */

/** @brief Non-maskable interrupt: halt in an infinite loop for debugger inspection. */
void NMI_Handler(void)
{
  for (;;)
  {
  }
}

/** @brief Hard fault: halt in an infinite loop (inspect LR/PSP/MSP, SCB->CFSR). */
void HardFault_Handler(void)
{
  /* Inspect LR/PSP/MSP and SCB->CFSR in the debugger. */
  for (;;)
  {
  }
}

/** @brief Memory-management fault: halt in an infinite loop. */
void MemManage_Handler(void)
{
  for (;;)
  {
  }
}

/** @brief Bus fault: halt in an infinite loop. */
void BusFault_Handler(void)
{
  for (;;)
  {
  }
}

/** @brief Usage fault: halt in an infinite loop. */
void UsageFault_Handler(void)
{
  for (;;)
  {
  }
}

/** @brief SysTick interrupt: advance the HAL millisecond timebase. */
void SysTick_Handler(void)
{
  HAL_IncTick();
}

/* ------------------------------------------------------------------------- */
/* Peripheral interrupts                                                     */
/* ------------------------------------------------------------------------- */

/** @brief DCMI interrupt: forwards to the MCAL DCMI driver. */
void DCMI_IRQHandler(void)
{
  mcal_dcmi_irq_handler();
}

/** @brief DMA2 Stream3 interrupt: forwards to the MCAL DMA handler. */
void DMA2_Stream3_IRQHandler(void)
{
  mcal_dcmi_dma_irq_handler();
}

/** @brief USART3 interrupt: forwards to the MCAL VCP UART driver. */
void USART3_IRQHandler(void)
{
  mcal_uart_irq_handler();
}

/** @} */
