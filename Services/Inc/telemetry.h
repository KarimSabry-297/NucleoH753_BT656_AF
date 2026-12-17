/**
 * @file    telemetry.h
 * @ingroup services
 * @brief   Services: line-oriented UART telemetry with integer/fixed-point
 *          formatting (no floating-point printf dependency).
 */
#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_config.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @defgroup telemetry Telemetry formatting
 * @ingroup services
 * @brief Build ASCII telemetry lines with integer-only formatting and send them over the VCP.
 * @{
 */

/** @brief Mutable ASCII line buffer and append state. */
typedef struct
{
  char     buf[TELEMETRY_LINE_MAX];  /**< Line content, always NUL-terminated */
  uint16_t len;                      /**< Number of buffered characters */
  bool     truncated;                /**< true once an append overflowed the buffer */
} telemetry_line_t;

/**
 * @brief Start a new empty line.
 * @param line Line buffer to reset.
 */
void tel_begin(telemetry_line_t *line);

/**
 * @brief Append one character.
 * @param line Line buffer.
 * @param c    Character to append.
 */
void tel_char(telemetry_line_t *line, char c);

/**
 * @brief Append a NUL-terminated string.
 * @param line Line buffer.
 * @param s    String to append.
 */
void tel_str(telemetry_line_t *line, const char *s);

/**
 * @brief Append an unsigned 32-bit decimal number.
 * @param line  Line buffer.
 * @param value Value to format.
 */
void tel_u32(telemetry_line_t *line, uint32_t value);

/**
 * @brief Append a signed 32-bit decimal number.
 * @param line  Line buffer.
 * @param value Value to format.
 */
void tel_i32(telemetry_line_t *line, int32_t value);

/**
 * @brief Append an unsigned 64-bit decimal number.
 * @param line  Line buffer.
 * @param value Value to format.
 */
void tel_u64(telemetry_line_t *line, uint64_t value);

/**
 * @brief Append a fixed-point number with the requested number of decimals.
 *
 * For example, @c tel_fixed(line, 1234.5678, 3) appends "1234.568".
 * Decimals above 6 are clamped; NaN and infinity are emitted as text.
 * Values above 1e12 are clamped to keep the integer conversion in range.
 *
 * @param line     Line buffer.
 * @param value    Floating-point value.
 * @param decimals Number of fractional digits (0..6).
 */
void tel_fixed(telemetry_line_t *line, double value, uint8_t decimals);

/**
 * @brief Terminate the line, append CRLF and transmit it over the VCP.
 * @param line Line buffer.
 */
void tel_send(telemetry_line_t *line);

/**
 * @brief Transmit a NUL-terminated string followed by CRLF.
 * @param text Text to send.
 */
void tel_text(const char *text);

/**
 * @brief Transmit raw bytes without adding a line terminator (PGM dump body).
 * @param data Byte pointer.
 * @param len  Number of bytes.
 */
void tel_raw(const uint8_t *data, size_t len);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* TELEMETRY_H */
