/**
 * @file    bt656_luma.c
 * @ingroup bt656_luma
 * @brief   Pure-C BT.656 8-bit 4:2:2 field helpers (host-testable, no HAL).
 */
#include "bt656_luma.h"
#include <string.h>

void bt656_extract_luma_field(const uint8_t *raw, uint8_t *luma,
                              uint16_t width, uint16_t height)
{
  uint32_t pixels = (uint32_t)width * (uint32_t)height;
  uint32_t i;

  if ((raw == NULL) || (luma == NULL))
  {
    return;
  }
  /* 4:2:2 packed Cb Y Cr Y: luma samples are at odd byte offsets. This holds
   * per line because a line is 2*width bytes (even) and lines are contiguous. */
  for (i = 0u; i < pixels; i++)
  {
    luma[i] = raw[(2u * i) + 1u];
  }
}

void bt656_build_synthetic_field(const uint8_t *luma, uint8_t *raw,
                                 uint16_t width, uint16_t height)
{
  uint32_t line_start;
  uint32_t y;
  uint32_t x;

  if ((raw == NULL) || (luma == NULL))
  {
    return;
  }
  for (y = 0u; y < (uint32_t)height; y++)
  {
    line_start = y * (uint32_t)width * 2u;
    for (x = 0u; x < (uint32_t)width; x += 2u)
    {
      uint32_t b = line_start + (2u * x);
      uint32_t i0 = (y * (uint32_t)width) + x;
      raw[b + 0u] = 128u;               /* Cb0 (neutral) */
      raw[b + 1u] = luma[i0];           /* Y0 */
      raw[b + 2u] = 128u;               /* Cr0 (neutral) */
      raw[b + 3u] = (x + 1u < (uint32_t)width) ? luma[i0 + 1u] : 128u; /* Y1 */
    }
  }
}

uint32_t bt656_format_pgm_header(char *dst, uint32_t dst_size,
                                 uint16_t width, uint16_t height)
{
  static const char magic[] = "P5\n";
  static const char maxval[] = "255\n";
  char digits[6];
  uint32_t pos = 0u;
  uint32_t i;
  uint32_t n;
  uint32_t value;

  if ((dst == NULL) || (dst_size == 0u))
  {
    return 0u;
  }

  /* "P5\n" */
  for (i = 0u; (i < 3u) && (pos + 1u < dst_size); i++)
  {
    dst[pos++] = magic[i];
  }

  /* width, then a space */
  value = width;
  n = 0u;
  do
  {
    digits[n++] = (char)('0' + (value % 10u));
    value /= 10u;
  } while ((value != 0u) && (n < sizeof(digits)));
  while ((n > 0u) && (pos + 1u < dst_size))
  {
    dst[pos++] = digits[--n];
  }
  if (pos + 1u < dst_size)
  {
    dst[pos++] = ' ';
  }

  /* height, then a newline */
  value = height;
  n = 0u;
  do
  {
    digits[n++] = (char)('0' + (value % 10u));
    value /= 10u;
  } while ((value != 0u) && (n < sizeof(digits)));
  while ((n > 0u) && (pos + 1u < dst_size))
  {
    dst[pos++] = digits[--n];
  }
  if (pos + 1u < dst_size)
  {
    dst[pos++] = '\n';
  }

  /* "255\n" */
  for (i = 0u; (i < 4u) && (pos + 1u < dst_size); i++)
  {
    dst[pos++] = maxval[i];
  }

  dst[pos] = '\0';
  return pos;
}

uint32_t bt656_pgm_size(uint16_t width, uint16_t height)
{
  char hdr[32];
  uint32_t hlen = bt656_format_pgm_header(hdr, sizeof(hdr), width, height);
  return hlen + ((uint32_t)width * (uint32_t)height);
}

int bt656_luma_selftest(void)
{
  enum { W = 16, H = 4 };
  uint8_t luma[W * H];
  uint8_t raw[W * H * 2];
  uint8_t out[W * H];
  int i;

  for (i = 0; i < (W * H); i++)
  {
    luma[i] = (uint8_t)((i * 37 + 11) & 0xFF);
  }
  memset(raw, 0, sizeof(raw));
  bt656_build_synthetic_field(luma, raw, W, H);

  /* Check canonical 4:2:2 layout: Cb Y Cr Y ... on the very first line. */
  if ((raw[0] != 128u) || (raw[1] != luma[0]) || (raw[2] != 128u) ||
      (raw[3] != luma[1]))
  {
    return 0;
  }

  memset(out, 0, sizeof(out));
  bt656_extract_luma_field(raw, out, W, H);
  if (memcmp(out, luma, sizeof(luma)) != 0)
  {
    return 0;
  }
  return 1;
}
