#!/usr/bin/env python3
"""Write the font of the disc guide (host/core/guide.cpp): a 4-bit GS texture and its glyph table.

The texture is PSMT4, 1024 texels wide, each texel a coverage level 0 to 15, two to a byte with the
left texel in the low nibble. The file has the rows the glyphs use (kGuideFontRows), and the GS
texture is the next power of two high. It has two faces of the printable ASCII range, the body text and the
heading. Regenerate with the Inter release (OFL 1.1, host/core/guidefont-OFL.txt):

    python3 -I host/core/make-guidefont.py Inter-SemiBold.otf Inter-Bold.otf host/core
"""
import sys

from PIL import Image, ImageDraw, ImageFont

WIDTH = 1024
PADDING = 3
FACES = (('Body', 0, 44), ('Heading', 1, 88))
CHARACTERS = [chr(c) for c in range(32, 127)]


def main() -> None:
    fonts = [ImageFont.truetype(path, size) for path, size in
             ((sys.argv[1 + index], size) for _, index, size in FACES)]
    glyphs = []
    x = y = row_height = 0
    for font in fonts:
        for character in CHARACTERS:
            left, top, right, bottom = font.getbbox(character, anchor='ls')
            width, height = max(right - left, 0), max(bottom - top, 0)
            if x + width + 2 * PADDING > WIDTH:
                x, y, row_height = 0, y + row_height, 0
            glyphs.append((font, character, x + PADDING, y + PADDING, width, height, left, top,
                           round(font.getlength(character) * 4)))
            x += width + 2 * PADDING
            row_height = max(row_height, height + 2 * PADDING)
        x, y, row_height = 0, y + row_height, 0
    rows = (y + 7) // 8 * 8
    texture_height = 1
    while texture_height < rows:
        texture_height *= 2
    atlas = Image.new('L', (WIDTH, rows), 0)
    draw = ImageDraw.Draw(atlas)
    for font, character, gx, gy, _, _, left, top, _ in glyphs:
        draw.text((gx - left, gy - top), character, fill=255, font=font, anchor='ls')
    pixels = atlas.tobytes()
    levels = bytes((value * 15 + 127) // 255 for value in pixels)
    packed = bytes(levels[i] | (levels[i + 1] << 4) for i in range(0, len(levels), 2))
    out = sys.argv[3]
    with open(f'{out}/guidefont.bin', 'wb') as file:
        file.write(packed)
    lines = [
        '// Written by host/core/make-guidefont.py: the glyphs of host/core/guidefont.bin.',
        '#pragma once', '', f'constexpr int kGuideFontHeight = {texture_height};',
        f'constexpr int kGuideFontRows = {rows};', f'constexpr int kGuideFontWidth = {WIDTH};', ''
    ]
    for name, index, size in FACES:
        ascent, descent = fonts[index].getmetrics()
        lines.append(f'constexpr int kGuide{name}Size = {size};')
        lines.append(f'constexpr int kGuide{name}LineHeight = {ascent + descent};')
        lines.append(f'constexpr GuideGlyph kGuide{name}Glyphs[] = {{')
        for font, character, gx, gy, width, height, left, top, advance in glyphs:
            if font is fonts[index]:
                lines.append(f'    {{{gx}, {gy}, {width}, {height}, {left}, {top}, {advance}}},')
        lines.extend(('};', ''))
    with open(f'{out}/guidefont.h', 'w', encoding='utf-8') as file:
        file.write('\n'.join(lines))


if __name__ == '__main__':
    main()
