/**
 * @file    mcal_mpu.h
 * @brief   MCAL: MPU regions and Cortex-M7 cache control for STM32H753.
 */
#ifndef MCAL_MPU_H
#define MCAL_MPU_H

/**
 * @brief Configure the MPU.
 *
 * Region 0 marks the whole AXI SRAM (0x24000000..0x2407FFFF, 512 KB) as
 * Normal, non-cacheable, shareable memory. The DCMI DMA writes the raw
 * BT.656 field there, so the Cortex-M7 D-cache must never hold dirty lines
 * for that region. Privileged code keeps the default memory map for all
 * other addresses (PRIVDEFENA).
 */
void mcal_mpu_init(void);

/** Enable I-cache and D-cache (call after mcal_mpu_init). */
void mcal_cache_enable(void);

#endif /* MCAL_MPU_H */
