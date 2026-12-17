/**
 * @file    bt656_luma.h
 * @ingroup services
 * @brief   Pure-C BT.656 8-bit 4:2:2 field helpers (host-testable, no HAL).
 *
 * A PAL field snapshot captured by the DCMI is stored as 288 active lines of
 * 1440 bytes:  Cb0 Y0 Cr0 Y1 Cb1 Y2 Cr1 Y3 ...  (720 luma + 720 chroma bytes
 * per line, little-endian packed into DMA words, no padding because
 * 1440 % 4 == 0). Therefore luma sample k of the field is raw[2*k + 1].
 */
#ifndef BT656_LUMA_H
#define BT656_LUMA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup bt656_luma BT.656 luma helpers + PGM dump
 * @ingroup services
 * @brief Luma extraction, synthetic field generation, PGM formatting and self-test.
 * @{
 */

/**
 * @brief Extract the Y (luma) plane from a raw BT.656 field buffer.
 * @param raw    Raw buffer (width*height*2 bytes), first byte = Cb0.
 * @param luma   Output luma plane (width*height bytes).
 * @param width  Field width in pixels (720 for PAL).
 * @param height Field height in lines (288 for one PAL field).
 */
void bt656_extract_luma_field(const uint8_t *raw, uint8_t *luma,
                              uint16_t width, uint16_t height);

/**
 * @brief Build a synthetic raw BT.656 field from a luma plane.
 *
 * Writes Y at odd byte offsets and neutral chroma bytes (128) at even
 * offsets. Used by firmware and host tests.
 *
 * @param luma   Input luma plane (width*height bytes).
 * @param raw    Output raw 4:2:2 field buffer (width*height*2 bytes).
 * @param width  Field width in pixels (even).
 * @param height Field height in lines.
 */
void bt656_build_synthetic_field(const uint8_t *luma, uint8_t *raw,
                                 uint16_t width, uint16_t height);

/**
 * @brief Format a binary PGM (P5) header into @p dst.
 * @param dst      Destination buffer.
 * @param dst_size Destination size in bytes, including the NUL terminator.
 * @param width    Image width in pixels.
 * @param height   Image height in lines.
 * @return Number of header bytes written (excluding NUL), or 0 on bad arguments.
 */
uint32_t bt656_format_pgm_header(char *dst, uint32_t dst_size,
                                 uint16_t width, uint16_t height);

/**
 * @brief Compute the total size of a PGM image (header + pixel body).
 * @param width  Image width in pixels.
 * @param height Image height in lines.
 * @return Total PGM size in bytes.
 */
uint32_t bt656_pgm_size(uint16_t width, uint16_t height);

/**
 * @brief Built-in extraction/packing round-trip self-test.
 * @return 1 on pass, 0 on failure.
 */
int bt656_luma_selftest(void);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* BT656_LUMA_H */
