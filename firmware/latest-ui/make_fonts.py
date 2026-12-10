"""Make ui_fonts.h and ui_lang.h: smooth (anti-aliased) fonts for the watch UI in four languages, and the word table.

    python firmware/latest-ui/make_fonts.py
    (needs Pillow, uharfbuzz and freetype-py; DejaVu Sans comes with matplotlib; downloads the Noto fonts once)

Words: ui_strings.py (English, Mandarin Chinese, Malay, Tamil). Each font gets only the Chinese characters and Tamil
letters its strings use. Tamil letters join and change shape (a consonant + vowel sign is one written unit), so each
unit is shaped with HarfBuzz, drawn as one picture and given a private code (U+E000 and up) that the strings use.

WHY own fonts: the GFX library's fonts are 1-bit (jagged) and are drawn one pixel at a time, which is slow over the
screen's QSPI bus. These store 16 levels of coverage per pixel (4 bits), and ui_text.h draws each letter as one block,
blended between the text and background colours, so text looks like the Figma storyboard and draws fast.

Roboto (fonts/Roboto-*.ttf): Apache License 2.0, https://github.com/googlefonts/roboto
DejaVu Sans (icons only: check mark, telephone, warning sign, chevron, which Roboto does not have): free licence
(Bitstream Vera / public domain changes), see https://dejavu-fonts.github.io/License.html
Noto Sans SC and Noto Sans Tamil (fonts/, downloaded, not in git): SIL Open Font License 1.1, https://fonts.google.com/noto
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


NOTO = {
    'zh': ('NotoSansSC.ttf', 'https://github.com/google/fonts/raw/main/ofl/notosanssc/NotoSansSC%5Bwght%5D.ttf'),
    'ta': ('NotoSansTamil.ttf', 'https://github.com/google/fonts/raw/main/ofl/notosanstamil/NotoSansTamil%5Bwdth%2Cwght%5D.ttf'),
}


def noto(script):
    name, url = NOTO[script]
    p = HERE / 'fonts' / name
    if not p.exists():
        import urllib.request
        print(f'downloading {name} ...')
        urllib.request.urlretrieve(url, p)
    return str(p)


def is_tamil(ch):
    return 0x0B80 <= ord(ch) <= 0x0BFF or ch in '\u200c\u200d'


def runs(text):
    """Split text into (kind, run): 'a' ASCII, 'ta' Tamil, 'zh' anything else (Chinese and its punctuation)."""
    out = []
    for ch in text:
        k = 'a' if ord(ch) < 0x80 else 'ta' if is_tamil(ch) else 'zh'
        if out and out[-1][0] == k:
            out[-1][1] += ch
        else:
            out.append([k, ch])
    return out


_shapers = {}
TAMIL_WIDTH = 80     # Noto Sans Tamil's width axis (62.5 to 100): Tamil words are long, so a little narrower


def shaper(script, weight):
    """(harfbuzz font, freetype face) for a Noto font at a weight; sizes are set per use."""
    key = (script, weight)
    if key not in _shapers:
        import freetype
        import uharfbuzz as hb
        path = noto(script)
        hbf = hb.Font(hb.Face(hb.Blob.from_file_path(path)))
        var = {'wght': weight, 'wdth': TAMIL_WIDTH} if script == 'ta' else {'wght': weight}
        hbf.set_variations(var)
        face = freetype.Face(path)
        face.set_var_design_coords(tuple(var.get(a.tag, a.default) for a in face.get_variation_info().axes))
        _shapers[key] = (hbf, face)
    return _shapers[key]


def shape(script, weight, text):
    import uharfbuzz as hb
    hbf, _ = shaper(script, weight)
    buf = hb.Buffer()
    buf.add_codepoints([ord(c) for c in text])
    buf.guess_segment_properties()
    hb.shape(hbf, buf, {})
    return buf.glyph_infos, buf.glyph_positions


def clusters(script, weight, run):
    """The written units of a run: Tamil consonant + vowel sign etc. stay together; Chinese is one per character."""
    if script == 'zh':
        return list(run)
    infos, _ = shape(script, weight, run)
    starts = sorted({i.cluster for i in infos} | {len(run)})
    return [run[a:b] for a, b in zip(starts, starts[1:])]


def render_unit(script, weight, size, text):
    """One written unit as a glyph: (w, h, xo, yo, adv, alpha 0..15)."""
    import freetype
    infos, poss = shape(script, weight, text)
    _, face = shaper(script, weight)
    face.set_char_size(int(round(size * 64)))
    k = size / face.units_per_EM
    pen, pieces = 0.0, []
    for info, pos in zip(infos, poss):
        face.load_glyph(info.codepoint, freetype.FT_LOAD_DEFAULT | freetype.FT_LOAD_NO_HINTING)
        face.glyph.render(freetype.FT_RENDER_MODE_NORMAL)
        bm = face.glyph.bitmap
        x = int(round(pen + pos.x_offset * k)) + face.glyph.bitmap_left
        y = -int(round(pos.y_offset * k)) - face.glyph.bitmap_top     # top of the bitmap vs the baseline
        if bm.width and bm.rows:
            pieces.append((x, y, bm.width, bm.rows, bytes(bm.buffer), bm.pitch))
        pen += pos.x_advance * k
    adv = int(round(pen))
    if not pieces:
        return 0, 0, 0, 0, adv, []
    x0 = min(p[0] for p in pieces); y0 = min(p[1] for p in pieces)
    x1 = max(p[0] + p[2] for p in pieces); y1 = max(p[1] + p[3] for p in pieces)
    w, h = x1 - x0, y1 - y0
    img = [0] * (w * h)
    for x, y, pw, ph, buf, pitch in pieces:
        for r in range(ph):
            for c in range(pw):
                v = buf[r * pitch + c]
                i = (y - y0 + r) * w + (x - x0 + c)
                if v > img[i]:
                    img[i] = v
    return w, h, x0, y0, adv, [(v * 15 + 127) // 255 for v in img]


PUA = {}            # Tamil unit (more than one code point) -> private code U+E000...


def unit_code(script, unit):
    if len(unit) == 1:
        return ord(unit)
    if unit not in PUA:
        PUA[unit] = 0xE000 + len(PUA)
    return PUA[unit]


def encode(text, weight=500):
    """The string as the watch stores it: Tamil units replaced by their codes."""
    out = []
    for kind, run in runs(text):
        if kind == 'ta':
            out += [chr(unit_code('ta', u)) for u in clusters('ta', weight, run)]
        else:
            out.append(run)
    return ''.join(out)


def needs(text, weight):
    """-> (ASCII characters, {code: (script, unit)}) a string needs."""
    asc, ext = set(), {}
    for kind, run in runs(text):
        if kind == 'a':
            asc |= set(run)
        else:
            for u in clusters(kind, weight, run):
                ext[unit_code(kind, u)] = (kind, u)
    return asc, ext


def font_weight(path):
    return 700 if 'Bold' in Path(path).name else 500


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


def pack(a, w, h, bits):
    off = len(bits)
    for r in range(h):                                   # rows padded to whole bytes, high nibble first
        row = a[r * w:(r + 1) * w] + ([0] if w % 2 else [])
        for i in range(0, len(row), 2):
            bits.append((row[i] << 4) | row[i + 1])
    return off


def build(name, path, size, chars, ext):
    """ext: {code: (script, unit)} of Chinese / Tamil units this font must draw."""
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    mapping = {ord(c): c for c in chars} if isinstance(chars, str) else dict(chars)
    first, last = min(mapping), max(mapping)
    bits, glyphs = bytearray(), []
    for code in range(first, last + 1):
        if code not in mapping:
            glyphs.append((len(bits), 0, 0, 0, 0, 0))
            continue
        w, h, xo, yo, adv, a = render(font, mapping[code])
        glyphs.append((pack(a, w, h, bits), w, h, adv, xo, yo))
    # Chinese / Tamil: same pixel size, made smaller only if a letter would stick out of the line's box
    weight = font_weight(path)
    xg, widths = [], {}
    for script in ('zh', 'ta'):
        units = sorted((c, u) for c, (s, u) in ext.items() if s == script)
        if not units:
            continue
        sz = float(size)
        for _ in range(4):
            r = [render_unit(script, weight, sz, u) for _, u in units]
            above = max([-g[3] for g in r if g[1]] + [1]); below = max([g[1] + g[3] for g in r if g[1]] + [0])
            # a little past the English line is fine: uiTextBox makes the box taller for these letters
            fit = min(1.0, ascent * 1.05 / above, (descent * 1.5 / below) if below else 1.0)
            if fit >= 0.999:
                break
            sz *= fit
        if sz < size * 0.999:
            print(f'  {name}: {script} drawn at {sz:.1f} px (not {size}) to fit the line')
        for (code, _), (w, h, xo, yo, adv, a) in zip(units, r):
            xg.append((code, (pack(a, w, h, bits), w, h, adv, xo, yo)))
            widths[code] = adv
    xg.sort()
    lines = [f'// {name}: {Path(path).stem} {size} px, {last - first + 1} glyphs + {len(xg)} Chinese/Tamil, {len(bits)} bytes']
    lines.append(f'static const uint8_t {name}_bits[] PROGMEM = {{')
    for i in range(0, len(bits), 24):
        lines.append('  ' + ','.join(str(b) for b in bits[i:i + 24]) + ',')
    lines.append('};')
    lines.append(f'static const UiGlyph {name}_glyphs[] PROGMEM = {{')
    for g in glyphs:
        lines.append('  {%d,%d,%d,%d,%d,%d},' % g)
    lines.append('};')
    if xg:
        lines.append(f'static const uint16_t {name}_xc[] PROGMEM = {{' + ','.join(str(c) for c, _ in xg) + '};')
        lines.append(f'static const UiGlyph {name}_xg[] PROGMEM = {{')
        for _, g in xg:
            lines.append('  {%d,%d,%d,%d,%d,%d},' % g)
        lines.append('};')
        xs = f'{name}_xc, {name}_xg, {len(xg)}'
    else:
        xs = 'nullptr, nullptr, 0'
    lines.append(f'static const UiFont {name} = {{{name}_bits, {name}_glyphs, {first}, {last}, {ascent}, {descent}, {xs}}};')
    for code, g in zip(range(first, last + 1), glyphs):
        widths[code] = g[3]
    return '\n'.join(lines), len(bits), widths


def c_str(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"') + '"'


def text_width(widths, s):
    s = s.replace('%d', '30').replace('%%', '%')
    return sum(widths.get(ord(c), widths.get(ord('?'), 0)) for c in s)


def main():
    import ui_strings as us
    specs = {spec[0]: spec for spec in FONTS}
    asc_need = {n: set() for n in specs}
    ext_need = {n: {} for n in specs}
    entries = []                                     # (en, fonts, maxw, [encoded zh, ms, ta])
    for en, fonts, maxw, *tr in us.STRINGS:
        enc = []
        for t in [en] + tr:
            for f in fonts:
                a, e = needs(t, font_weight(specs[f][1]))
                asc_need[f] |= a
                ext_need[f].update(e)
        for t in tr:
            enc.append(encode(t))
        entries.append((en, fonts, maxw, [en] + tr, enc))
    native = [encode(n) for n in us.LANG_NATIVE]
    for n in us.LANG_NATIVE:
        for f in us.LANG_NATIVE_FONTS:
            a, e = needs(n, font_weight(specs[f][1]))
            asc_need[f] |= a
            ext_need[f].update(e)

    parts, total, widths = [], 0, {}
    for name, path, size, chars in FONTS:
        if isinstance(chars, str) and chars != ASCII:          # a subset font: add the letters translations use
            chars = ''.join(sorted(set(chars) | asc_need[name]))
        text, n, widths[name] = build(name, path, size, chars, ext_need[name])
        parts.append(text)
        total += n
    head = ('// Generated by make_fonts.py (Roboto text, Noto Sans SC / Tamil, DejaVu Sans icons; anti-aliased, 4 bits per '
            'pixel). Do not edit.\n#pragma once\n#include "ui_text.h"\n\n')
    OUT.write_text(head + '\n\n'.join(parts) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {OUT.name}: {len(FONTS)} fonts, {total / 1024:.0f} KB of glyph data')

    # too wide?
    langs = ['en', 'zh', 'ms', 'ta']
    for en, fonts, maxw, texts, _ in entries:
        if not maxw or '%s' in en:
            continue
        for lang, t in zip(langs, texts):
            ws = {f: text_width(widths[f], encode(t)) for f in fonts}
            if min(ws.values()) > maxw:
                print(f'  TOO WIDE [{lang}] {t!r}: ' + ', '.join(f'{f} {w}' for f, w in ws.items()) + f' > {maxw}')

    L = ['// Generated by make_fonts.py from ui_strings.py. Do not edit: change ui_strings.py and run make_fonts.py.',
         '// Tamil letters are stored as private codes (U+E000...), one per written unit, drawn from ui_fonts.h.',
         '#pragma once', '#include <string.h>', '', 'extern int ui_lang;   // 0 English, 1 Mandarin Chinese, 2 Malay, 3 Tamil', '',
         'struct UiTr { const char* en; const char* t[3]; };', 'static const UiTr UI_TR[] = {']
    for en, _, _, _, enc in entries:
        L.append(f'  {{{c_str(en)}, {{{", ".join(c_str(e) for e in enc)}}}}},')
    L += ['};', '',
          '// The words for s in the watch\'s language (s itself if English, or if s is not in the table).',
          'const char* uiTr(const char* s) {',
          '  if (ui_lang <= 0 || ui_lang > 3 || !s) return s;',
          '  for (size_t i = 0; i < sizeof(UI_TR) / sizeof(UI_TR[0]); i++)',
          '    if (strcmp(s, UI_TR[i].en) == 0) return UI_TR[i].t[ui_lang - 1];',
          '  return s;', '}', '',
          'static const char* const LANG_NATIVE[4] = {' + ', '.join(c_str(n) for n in native) + '};',
          'static const char* const LANG_CODES[4]  = {' + ', '.join(c_str(c) for c in us.LANG_CODES) + '};', '']
    (HERE / 'ui_lang.h').write_text('\n'.join(L), encoding='utf-8', newline='\n')
    print(f'wrote ui_lang.h: {len(entries)} strings, {len(PUA)} Tamil units')


if __name__ == '__main__':
    sys.path.insert(0, str(HERE))
    main()
