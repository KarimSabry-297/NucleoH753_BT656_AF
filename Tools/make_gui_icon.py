#!/usr/bin/env python3
"""Generate the multi-resolution Windows icon used by the GUI release.

Pure standard library (no Pillow needed).  The icon is rendered from signed
distance shapes at 768x768 and area-downsampled into PNG-compressed ICO
entries (256, 128, 64, 48, 32 and 16 pixels).
"""

from __future__ import annotations

import argparse
import math
import struct
import zlib
from pathlib import Path

SIZES = (256, 128, 64, 48, 32, 16)
MASTER = 768  # divisible by every icon size


def _clamp(value: float, low: float = 0.0, high: float = 1.0) -> float:
    return low if value < low else high if value > high else value


def _smoothstep(edge0: float, edge1: float, value: float) -> float:
    if edge0 == edge1:
        return 1.0 if value >= edge1 else 0.0
    t = _clamp((value - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def _rrect_sdf(px: float, py: float, cx: float, cy: float,
               hx: float, hy: float, radius: float) -> float:
    qx = abs(px - cx) - (hx - radius)
    qy = abs(py - cy) - (hy - radius)
    outside = math.hypot(max(qx, 0.0), max(qy, 0.0))
    inside = min(max(qx, qy), 0.0)
    return outside + inside - radius


def _circle_sdf(px: float, py: float, cx: float, cy: float,
                radius: float) -> float:
    return math.hypot(px - cx, py - cy) - radius


def _mix(a: tuple[int, int, int], b: tuple[int, int, int],
         t: float) -> tuple[float, float, float]:
    return (a[0] + (b[0] - a[0]) * t,
            a[1] + (b[1] - a[1]) * t,
            a[2] + (b[2] - a[2]) * t)


def _shade(px: float, py: float) -> tuple[int, int, int, int]:
    # Pixel-accurate anti-aliasing at master resolution.
    aa = 1.5 / (MASTER / 2.0)

    # Rounded-square background with a vertical gradient and soft top glow.
    bg_sdf = _rrect_sdf(px, py, 0.0, 0.0, 0.94, 0.94, 0.21)
    bg_alpha = 1.0 - _smoothstep(-aa, aa, bg_sdf)
    if bg_alpha <= 0.0:
        return 0, 0, 0, 0
    vertical = _clamp((py + 0.94) / 1.88)
    r, g, b = _mix((6, 22, 38), (11, 74, 104), vertical)
    glow = max(0.0, 1.0 - math.hypot(px + 0.25, py + 0.32) / 0.95)
    glow = glow * glow * 0.20
    r += (40 - r) * glow
    g += (150 - g) * glow
    b += (190 - b) * glow

    # Four focus brackets (shifted slightly upward so the dot reads centered).
    cy_shift = -0.02
    bracket_sdf = 1e9
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            # horizontal arm: x from 0.24 to 0.56, y centred on 0.56*sy
            horizontal = _rrect_sdf(
                px, py, sx * 0.40, sy * 0.56 + cy_shift,
                0.17, 0.06, 0.055)
            # vertical arm: y from 0.24 to 0.56, x centred on 0.56*sx
            vertical = _rrect_sdf(
                px, py, sx * 0.56, sy * 0.40 + cy_shift,
                0.06, 0.17, 0.055)
            bracket_sdf = min(bracket_sdf, horizontal, vertical)
    bracket_alpha = 1.0 - _smoothstep(-aa, aa, bracket_sdf)
    if bracket_alpha > 0.0:
        shade = _clamp((py + 0.56 - cy_shift) / 1.12)
        br, bg, bb = _mix((132, 244, 255), (30, 184, 240), shade)
        r = r * (1.0 - bracket_alpha) + br * bracket_alpha
        g = g * (1.0 - bracket_alpha) + bg * bracket_alpha
        b = b * (1.0 - bracket_alpha) + bb * bracket_alpha

    # Amber focus-lock dot with a small highlight.
    dot_sdf = _circle_sdf(px, py, 0.0, cy_shift, 0.185)
    dot_alpha = 1.0 - _smoothstep(-aa, aa, dot_sdf)
    if dot_alpha > 0.0:
        radial = _clamp(math.hypot(px, py - cy_shift) / 0.185)
        dr, dg, db = _mix((255, 217, 112), (245, 158, 11), radial)
        r = r * (1.0 - dot_alpha) + dr * dot_alpha
        g = g * (1.0 - dot_alpha) + dg * dot_alpha
        b = b * (1.0 - dot_alpha) + db * dot_alpha
    glint_sdf = _circle_sdf(px, py, -0.060, cy_shift - 0.065, 0.052)
    glint_alpha = (1.0 - _smoothstep(-aa, aa, glint_sdf)) * 0.78
    if glint_alpha > 0.0:
        r = r * (1.0 - glint_alpha) + 255.0 * glint_alpha
        g = g * (1.0 - glint_alpha) + 248.0 * glint_alpha
        b = b * (1.0 - glint_alpha) + 214.0 * glint_alpha

    return (int(round(_clamp(r, 0, 255))),
            int(round(_clamp(g, 0, 255))),
            int(round(_clamp(b, 0, 255))),
            int(round(bg_alpha * 255.0)))


def _render_master() -> bytearray:
    pixels = bytearray(MASTER * MASTER * 4)
    scale = 2.0 / MASTER
    index = 0
    for y in range(MASTER):
        py = (y + 0.5) * scale - 1.0
        for x in range(MASTER):
            px = (x + 0.5) * scale - 1.0
            pixels[index:index + 4] = bytes(_shade(px, py))
            index += 4
    return pixels


def _downsample(master: bytes, size: int) -> bytes:
    block = MASTER // size
    out = bytearray(size * size * 4)
    area = block * block
    for y in range(size):
        for x in range(size):
            r = g = b = a = 0
            for by in range(block):
                row = ((y * block + by) * MASTER + x * block) * 4
                for bx in range(block):
                    pos = row + bx * 4
                    r += master[pos]
                    g += master[pos + 1]
                    b += master[pos + 2]
                    a += master[pos + 3]
            dst = (y * size + x) * 4
            out[dst] = (r + area // 2) // area
            out[dst + 1] = (g + area // 2) // area
            out[dst + 2] = (b + area // 2) // area
            out[dst + 3] = (a + area // 2) // area
    return bytes(out)


def _chunk(tag: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)


def encode_png_rgba(width: int, height: int, pixels: bytes) -> bytes:
    if len(pixels) != width * height * 4:
        raise ValueError("RGBA buffer does not match width*height")
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * width * 4:(y + 1) * width * 4])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n"
            + _chunk(b"IHDR", ihdr)
            + _chunk(b"IDAT", zlib.compress(bytes(raw), 9))
            + _chunk(b"IEND", b""))


def build_ico(sizes=SIZES) -> bytes:
    master = _render_master()
    images = []
    for size in sizes:
        pixels = _downsample(master, size)
        png = encode_png_rgba(size, size, pixels)
        images.append((size, png))

    header = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = []
    for size, png in images:
        dimension = 0 if size >= 256 else size
        entries.append(struct.pack(
            "<BBBBHHII", dimension, dimension, 0, 0, 1, 32, len(png), offset))
        offset += len(png)
    return header + b"".join(entries) + b"".join(png for _, png in images)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "output", nargs="?", default=str(Path(__file__).with_name("af_gui.ico")),
        help="destination .ico file (default: Tools/af_gui.ico)")
    parser.add_argument(
        "--preview", help="also write a 256x256 RGBA PNG preview here")
    args = parser.parse_args(argv)

    ico = build_ico()
    Path(args.output).write_bytes(ico)
    print(f"wrote {len(ico)} bytes to {args.output}")
    if args.preview:
        master = _render_master()
        png = encode_png_rgba(256, 256, _downsample(master, 256))
        Path(args.preview).write_bytes(png)
        print(f"wrote preview to {args.preview}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
