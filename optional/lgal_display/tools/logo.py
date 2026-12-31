#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes the logo of the first picture out of a PNG of the brand repository, which keeps it:
logo.py <in.png> <pixels> <background rrggbb> <out.c>

The display has no transparency, so the logo gets the background of the pictures."""

import pathlib
import struct
import sys
import zlib


def read(png: bytes) -> tuple[int, int, bytearray]:
    """Width, height and RGBA of a PNG with 8 bits a channel, as the exports of the brand are"""
    at, data, size = 8, b"", None
    while at < len(png):
        length, kind = struct.unpack(">I4s", png[at:at + 8])
        body = png[at + 8:at + 8 + length]
        if kind == b"IHDR":
            size = struct.unpack(">2I5B", body)
        elif kind == b"IDAT":
            data += body
        at += 12 + length
    if not size or size[2:4] != (8, 6) or size[6]:
        raise SystemExit("logo.py: only PNG files with RGBA, 8 bits, not interlaced")
    width, height = size[:2]
    raw, out, row = zlib.decompress(data), bytearray(), bytearray(width * 4)
    for y in range(height):
        start = y * (width * 4 + 1)
        filtered, line = raw[start], bytearray(raw[start + 1:start + 1 + width * 4])
        for i in range(width * 4):
            left, up = line[i - 4] if i >= 4 else 0, row[i]
            corner = row[i - 4] if i >= 4 else 0
            if filtered == 1:
                line[i] = line[i] + left & 255
            elif filtered == 2:
                line[i] = line[i] + up & 255
            elif filtered == 3:
                line[i] = line[i] + (left + up) // 2 & 255
            elif filtered == 4:
                far = left + up - corner
                near = min((abs(far - left), 0, left), (abs(far - up), 1, up), (abs(far - corner), 2, corner))[2]
                line[i] = line[i] + near & 255
        out += line
        row = line
    return width, height, out


def scaled(width: int, height: int, rgba: bytearray, pixels: int, back: tuple[int, ...]) -> list[int]:
    """RGB565, each pixel the mean of those it covers"""
    out = []
    for y in range(pixels):
        rows = range(y * height // pixels, max((y + 1) * height // pixels, y * height // pixels + 1))
        for x in range(pixels):
            columns = range(x * width // pixels, max((x + 1) * width // pixels, x * width // pixels + 1))
            total, count = [0, 0, 0], len(rows) * len(columns)
            for v in rows:
                for u in columns:
                    r, g, b, a = rgba[(v * width + u) * 4:(v * width + u) * 4 + 4]
                    for i, c in enumerate((r, g, b)):
                        total[i] += c * a + back[i] * (255 - a)
            r, g, b = (t // (count * 255) for t in total)
            out.append(r >> 3 << 11 | g >> 2 << 5 | b >> 3)
    return out


def main(source: str, pixels: str, back: str, target: str) -> None:
    size = int(pixels)
    ground = tuple(int(back[i:i + 2], 16) for i in (0, 2, 4))
    values = scaled(*read(pathlib.Path(source).read_bytes()), size, ground)
    lines = "\n".join("    " + ", ".join(f"{v:#06x}" for v in values[i:i + 16]) + "," for i in range(0, len(values), 16))
    pathlib.Path(target).write_text(
        '// Made by logo.py out of the logo of the brand repository (see its TRADEMARKS.md)\n#include "lvgl.h"\n\n'
        f"static const uint16_t data[] = {{\n{lines}\n}};\n\n"
        "const lv_image_dsc_t lgal_logo = {\n"
        f"    .header = {{.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = {size}, .h = {size}, .stride = {size * 2}}},\n"
        "    .data_size = sizeof(data),\n    .data = (const uint8_t *)data,\n};\n", encoding="utf-8")


if __name__ == "__main__":
    main(*sys.argv[1:5])
