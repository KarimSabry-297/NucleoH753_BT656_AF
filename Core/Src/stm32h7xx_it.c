/**
 * @file    stm32h7xx_it.c
 * @brief   Cortex-M7 and peripheral interrupt handlers.
 *
 * Only the interrupts used by this firmware are implemented; all other
 * vectors fall back to the weak Default_Handler in the startup file.
 */
#include "stm32h7xx_hal.h"
#include "mcal_dcmi.h"
#include "mcal_uart.h"

/* ------------------------------------------------------------------------- */
/* Cortex-M7 exceptions                                                      */
/* ------------------------------------------------------------------------- */

void NMI_Handler(void)
{
  for (;;)
  {
  }
}

void HardFault_Handler(void)
{
  /* Inspect LR/PSP/MSP and SCB->CFSR in the debugger. */
  for (;;)
  {
  }
}

void MemManage_Handler(void)
{
  for (;;)
  {
  }
}

void BusFault_Handler(void)
{
  for (;;)
  {
  }
}

void UsageFault_Handler(void)
{
  for (;;)
  {
  }
}

void SysTick_Handler(void)
{
  HAL_IncTick();
}

/* ------------------------------------------------------------------------- */
/* Peripheral interrupts                                                     */
/* ------------------------------------------------------------------------- */

void DCMI_IRQHandler(void)
{
  mcal_dcmi_irq_handler();
}

void DMA2_Stream3_IRQHandler(void)
{
  mcal_dcmi_dma_irq_handler();
}

void USART3_IRQHandler(void)
{
  mcal_uart_irq_handler();
}
