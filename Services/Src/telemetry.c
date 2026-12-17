/**
 * @file    telemetry.c
 * @ingroup telemetry
 * @brief   Services: line-oriented UART telemetry.
 *
 * All numeric formatting is done with integer arithmetic so the firmware does
 * not need the newlib floating-point printf machinery.
 */
#include "telemetry.h"
#include "mcal_uart.h"
#include <math.h>
#include <string.h>

static void line_putc(telemetry_line_t *line, char c)
{
  if (line->len < (TELEMETRY_LINE_MAX - 1u))
  {
    line->buf[line->len++] = c;
  }
  else
  {
    line->truncated = true;
  }
}

void tel_begin(telemetry_line_t *line)
{
  if (line == NULL)
  {
    return;
  }
  line->len = 0u;
  line->truncated = false;
  line->buf[0] = '\0';
}

void tel_char(telemetry_line_t *line, char c)
{
  if (line != NULL)
  {
    line_putc(line, c);
    line->buf[line->len] = '\0';
  }
}

void tel_str(telemetry_line_t *line, const char *s)
{
  if ((line == NULL) || (s == NULL))
  {
    return;
  }
  while (*s != '\0')
  {
    line_putc(line, *s++);
  }
  line->buf[line->len] = '\0';
}

static void line_u64(telemetry_line_t *line, uint64_t value)
{
  char digits[21];
  uint32_t n = 0u;

  do
  {
    digits[n++] = (char)('0' + (uint32_t)(value % 10u));
    value /= 10u;
  } while ((value != 0u) && (n < sizeof(digits)));

  while (n > 0u)
  {
    line_putc(line, digits[--n]);
  }
  line->buf[line->len] = '\0';
}

void tel_u32(telemetry_line_t *line, uint32_t value)
{
  if (line != NULL)
  {
    line_u64(line, (uint64_t)value);
  }
}

void tel_u64(telemetry_line_t *line, uint64_t value)
{
  if (line != NULL)
  {
    line_u64(line, value);
  }
}

void tel_i32(telemetry_line_t *line, int32_t value)
{
  if (line == NULL)
  {
    return;
  }
  if (value < 0)
  {
    line_putc(line, '-');
    line_u64(line, (uint64_t)(-(int64_t)value));
  }
  else
  {
    line_u64(line, (uint64_t)value);
  }
}

void tel_fixed(telemetry_line_t *line, double value, uint8_t decimals)
{
  static const uint64_t pow10[] = { 1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u };
  uint64_t scale;
  uint64_t scaled;
  uint64_t ipart;
  uint64_t fpart;
  bool negative = false;
  uint8_t i;

  if (line == NULL)
  {
    return;
  }
  if (decimals > 6u)
  {
    decimals = 6u;
  }
  if (isnan(value))
  {
    tel_str(line, "nan");
    return;
  }
  if (isinf(value))
  {
    tel_str(line, (value < 0.0) ? "-inf" : "inf");
    return;
  }
  if (value < 0.0)
  {
    negative = true;
    value = -value;
  }
  /* Keep the integer conversion inside uint64 range. */
  if (value > 1.0e12)
  {
    value = 1.0e12;
  }

  scale = pow10[decimals];
  scaled = (uint64_t)((value * (double)scale) + 0.5);
  ipart = scaled / scale;
  fpart = scaled % scale;

  if (negative && ((ipart != 0u) || (fpart != 0u)))
  {
    line_putc(line, '-');
  }
  line_u64(line, ipart);
  if (decimals > 0u)
  {
    line_putc(line, '.');
    /* zero-padded fractional part */
    for (i = decimals; i > 0u; i--)
    {
      uint64_t div = pow10[i - 1u];
      line_putc(line, (char)('0' + (uint32_t)(fpart / div)));
      fpart %= div;
    }
  }
  line->buf[line->len] = '\0';
}

void tel_send(telemetry_line_t *line)
{
  if (line == NULL)
  {
    return;
  }
  line->buf[line->len] = '\0';
  (void)mcal_uart_puts(line->buf);
  (void)mcal_uart_puts("\r\n");
}

void tel_text(const char *text)
{
  if (text == NULL)
  {
    return;
  }
  (void)mcal_uart_puts(text);
  (void)mcal_uart_puts("\r\n");
}

void tel_raw(const uint8_t *data, size_t len)
{
  size_t offset = 0u;

  while (offset < len)
  {
    size_t chunk = len - offset;
    if (chunk > 1024u)
    {
      chunk = 1024u;
    }
    if (mcal_uart_write(&data[offset], chunk) != 0)
    {
      return;
    }
    offset += chunk;
  }
}
