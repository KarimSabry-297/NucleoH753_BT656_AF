/**
 * @file    mcal_mpu.c
 * @ingroup mcal_mpu
 * @brief   MCAL: MPU regions and Cortex-M7 cache control for STM32H753.
 */
#include "mcal_mpu.h"
#include "stm32h7xx.h"
#include "mpu_armv7.h"

/** @brief Base address of AXI SRAM (DCMI DMA destination buffer). */
#define MPU_AXI_SRAM_BASE        0x24000000UL
/** @brief MPU region size covering the full 512 KB AXI SRAM. */
#define MPU_AXI_SRAM_SIZE        ARM_MPU_REGION_SIZE_512KB

void mcal_mpu_init(void)
{
  ARM_MPU_Disable();

  /* Region 0: AXI SRAM, Normal non-cacheable shareable (TEX=1, C=0, B=0).
   * Attribute encoding passed to ARM_MPU_RASR:
   *   DisableExec=0, AP=full access, TEX=1, Shareable=1, C=0, B=0.
   */
  ARM_MPU_SetRegion(ARM_MPU_RBAR(0, MPU_AXI_SRAM_BASE),
                    ARM_MPU_RASR(0, ARM_MPU_AP_FULL, 1, 1, 0, 0, 0,
                                 MPU_AXI_SRAM_SIZE));

  /* Region 1..7 unused (disabled). PRIVDEFENA keeps the default map for
   * Flash, DTCM, D2 SRAM, peripherals and the PPB. */
  ARM_MPU_Enable(MPU_CTRL_PRIVDEFENA_Msk);

  __DSB();
  __ISB();
}

void mcal_cache_enable(void)
{
  SCB_EnableICache();
  SCB_EnableDCache();
  __DSB();
  __ISB();
}
