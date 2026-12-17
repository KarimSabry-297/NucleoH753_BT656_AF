/**
 * @file    mcal_mpu.h
 * @ingroup mcal
 * @brief   MCAL: MPU regions and Cortex-M7 cache control for STM32H753.
 */
#ifndef MCAL_MPU_H
#define MCAL_MPU_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup mcal_mpu MPU & caches
 * @ingroup mcal
 * @brief AXI SRAM non-cacheable region for DCMI DMA and Cortex-M7 cache setup.
 * @{
 */

/**
 * @brief Configure the MPU.
 *
 * Region 0 marks the whole AXI SRAM (0x24000000..0x2407FFFF, 512 KB) as
 * Normal, non-cacheable, shareable memory. The DCMI DMA writes the raw
 * BT.656 field there, so the Cortex-M7 D-cache must never hold dirty lines
 * for that region. Privileged code keeps the default memory map for all
 * other addresses (@c PRIVDEFENA).
 *
 * @note Must run before @ref mcal_cache_enable so no cache line is
 *       speculatively allocated for the DMA buffer.
 */
void mcal_mpu_init(void);

/**
 * @brief Enable the Cortex-M7 instruction and data caches.
 *
 * Call after @ref mcal_mpu_init and after the clock tree is configured.
 */
void mcal_cache_enable(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* MCAL_MPU_H */
