"""Make ui_fonts.h: smooth (anti-aliased) fonts for the watch UI: Roboto for text, DejaVu Sans for the icons.

    python firmware/latest-ui/make_fonts.py          (needs Pillow; DejaVu Sans comes with matplotlib)

WHY own fonts: the GFX library's fonts are 1-bit (jagged) and are drawn one pixel at a time, which is slow over the
screen's QSPI bus. These store 16 levels of coverage per pixel (4 bits), and ui_text.h draws each letter as one block,
blended between the text and background colours, so text looks like the Figma storyboard and draws fast.

Roboto (fonts/Roboto-*.ttf): Apache License 2.0, https://github.com/googlefonts/roboto
DejaVu Sans (icons only: check mark, telephone, warning sign, chevron, which Roboto does not have): free licence
(Bitstream Vera / public domain changes), see https://dejavu-fonts.github.io/License.html
"""
import os
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
OUT = HERE / 'ui_fonts.h'


def roboto(weight):
    p = HERE / 'fonts' / f'Roboto-{weight}.ttf'
    if not p.exists():
        sys.exit(f'{p} not found')
    return str(p)


def dejavu(bold):
    name = 'DejaVuSans-Bold.ttf' if bold else 'DejaVuSans.ttf'
    try:
        import matplotlib
        p = Path(matplotlib.__file__).parent / 'mpl-data' / 'fonts' / 'ttf' / name
        if p.exists():
            return str(p)
    except ImportError:
        pass
    sys.exit(f'{name} not found: pip install matplotlib (it ships DejaVu Sans)')


ASCII = ''.join(chr(c) for c in range(0x20, 0x7F))
# name, font file, pixel size, characters (a string, or {ascii code: unicode char} for icons)
FONTS = [
    ('F_CLOCK',   roboto('Medium'), 135, '-0123456789:'),
    ('F_TITLE',   roboto('Bold'),    32, ASCII),
    ('F_ALERT',   roboto('Bold'),    40, ASCII),   # "Fall detected" on the fall screens
    ('F_H1',      roboto('Medium'),  32, ASCII),   # "Are you okay?"
    ('F_HUGE',    roboto('Bold'),    60, ' QuickHelpProcesingChk.'),   # Quick Help / Checking titles (only their letters)
    ('F_TITLE_XL', roboto('Bold'),   50, " HelpYou'reOKquestd"),        # "Help requested", "You're OK"
    ('F_BTN_XL',  roboto('Bold'),    35, ' Sendhlpart'),                # "Send help alert"
    ('F_BTN_L',   roboto('Bold'),    30, ASCII),   # big buttons on the fall and processing screens
    ('F_SUB',     roboto('Medium'),  30, ASCII),   # date, subtitles, "Understanding your response"
    ('F_BODY_L',  roboto('Medium'),  27, ASCII),   # "Notifying caregiver...", network name
    ('F_MED25',   roboto('Medium'),  25, ASCII),   # status lines under big titles
    ('F_BOLD25',  roboto('Bold'),    25, ASCII),   # countdown warning
    ('F_BTN_B',   roboto('Bold'),    22, ASCII),   # Settings rows
    ('F_H2',      roboto('Medium'),  26, ASCII),
    ('F_BTN',     roboto('Medium'),  22, ASCII),
    ('F_BODY',    roboto('Medium'),  23, ASCII),   # Medium, not Regular: thin strokes are hard to read on the watch
    ('F_SMALL',   roboto('Medium'),  20, ASCII),
    ('F_SMALL_M', roboto('Medium'),  19, ASCII),
    ('F_ICON_BIG',   dejavu(True), 52, {ord('C'): '✓', ord('P'): '☎', ord('W'): '⚠'}),  # check, phone, warning
    ('F_ICON_HUGE',  dejavu(True), 76, {ord('W'): '⚠'}),                                         # warning (fall screens)
    ('F_ICON_SMALL', dejavu(True), 24, {ord('C'): '✓', ord('>'): '›'}),                     # check, list chevron
]


def render(font, ch):
    """-> (w, h, xo, yo, adv, alpha bytes 0..15 row by row). yo: top of the box relative to the baseline."""
    adv = int(round(font.getlength(ch)))
    x0, y0, x1, y1 = font.getbbox(ch, anchor='ls')
    w, h = max(x1 - x0, 0), max(y1 - y0, 0)
    if w == 0 or h == 0:
        return 0, 0, 0, 0, adv, []
    img = Image.new('L', (w, h), 0)
    ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor='ls')
    px = list(img.tobytes())
    return w, h, x0, y0, adv, [(v * 15 + 127) // 255 for v in px]


def build(name, path, size, chars):
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    if isinstance(chars, str):
        mapping = {ord(c): c for c in chars}
    else:
        mapping = dict(chars)
    first, last = min(mapping), max(mapping)
    bits, glyphs = bytearray(), []
    for code in range(first, last + 1):
        if code not in mapping:
            glyphs.append((len(bits), 0, 0, 0, 0, 0))
            continue
        w, h, xo, yo, adv, a = render(font, mapping[code])
        off = len(bits)
        for r in range(h):                                   # rows padded to whole bytes, high nibble first
            row = a[r * w:(r + 1) * w] + ([0] if w % 2 else [])
            for i in range(0, len(row), 2):
                bits.append((row[i] << 4) | row[i + 1])
        glyphs.append((off, w, h, adv, xo, yo))
    lines = [f'// {name}: {Path(path).stem} {size} px, {last - first + 1} glyphs, {len(bits)} bytes']
    lines.append(f'static const uint8_t {name}_bits[] PROGMEM = {{')
    for i in range(0, len(bits), 24):
        lines.append('  ' + ','.join(str(b) for b in bits[i:i + 24]) + ',')
    lines.append('};')
    lines.append(f'static const UiGlyph {name}_glyphs[] PROGMEM = {{')
    for g in glyphs:
        lines.append('  {%d,%d,%d,%d,%d,%d},' % g)
    lines.append('};')
    lines.append(f'static const UiFont {name} = {{{name}_bits, {name}_glyphs, {first}, {last}, {ascent}, {descent}}};')
    return '\n'.join(lines), len(bits)


def main():
    parts, total = [], 0
    for spec in FONTS:
        text, n = build(*spec)
        parts.append(text)
        total += n
    head = ('// Generated by make_fonts.py (Roboto text, DejaVu Sans icons, anti-aliased, 4 bits per pixel). Do not edit.\n'
            '#pragma once\n#include "ui_text.h"\n\n')
    OUT.write_text(head + '\n\n'.join(parts) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {OUT.name}: {len(FONTS)} fonts, {total / 1024:.0f} KB of glyph data')


if __name__ == '__main__':
    main()
