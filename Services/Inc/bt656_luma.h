/**
 * @file    bt656_luma.h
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
 * @brief Extract the Y (luma) plane from a raw BT.656 field buffer.
 * @param raw    Raw buffer (width*height*2 bytes), first byte = Cb0.
 * @param luma   Output luma plane (width*height bytes).
 * @param width  Field width in pixels (720 for PAL).
 * @param height Field height in lines (288 for one PAL field).
 */
void bt656_extract_luma_field(const uint8_t *raw, uint8_t *luma,
                              uint16_t width, uint16_t height);

/**
 * @brief Build a synthetic raw BT.656 field from a luma plane (Y at odd byte
 *        offsets, chroma bytes set to neutral 128). Used by tests/self-test.
 */
void bt656_build_synthetic_field(const uint8_t *luma, uint8_t *raw,
                                 uint16_t width, uint16_t height);

/** @return PGM P5 header length written by bt656_format_pgm_header. */
uint32_t bt656_format_pgm_header(char *dst, uint32_t dst_size,
                                 uint16_t width, uint16_t height);

/** @return total PGM body size (header + width*height bytes). */
uint32_t bt656_pgm_size(uint16_t width, uint16_t height);

/** Self-test of extraction/packing round-trip. @return true on pass. */
int bt656_luma_selftest(void);

#ifdef __cplusplus
}
#endif

#endif /* BT656_LUMA_H */
