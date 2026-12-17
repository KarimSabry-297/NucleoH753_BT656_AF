/**
 * @file    telemetry.h
 * @brief   Services: line-oriented UART telemetry with integer/fixed-point
 *          formatting (no floating-point printf dependency).
 */
#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_config.h"

typedef struct
{
  char     buf[TELEMETRY_LINE_MAX];
  uint16_t len;
  bool     truncated;
} telemetry_line_t;

/** Start a new line. */
void tel_begin(telemetry_line_t *line);

/** Append helpers (silently truncate once the line is full). */
void tel_char(telemetry_line_t *line, char c);
void tel_str(telemetry_line_t *line, const char *s);
void tel_u32(telemetry_line_t *line, uint32_t value);
void tel_i32(telemetry_line_t *line, int32_t value);
void tel_u64(telemetry_line_t *line, uint64_t value);

/** Append a fixed-point number, e.g. tel_fixed(line, 1234.5678, 3). */
void tel_fixed(telemetry_line_t *line, double value, uint8_t decimals);

/** Append "\r\n" and transmit the line. */
void tel_send(telemetry_line_t *line);

/** Transmit a NUL-terminated string followed by CRLF. */
void tel_text(const char *text);

/** Transmit raw bytes (used by the PGM dump). */
void tel_raw(const uint8_t *data, size_t len);

#endif /* TELEMETRY_H */
