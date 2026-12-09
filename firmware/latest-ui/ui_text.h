// ui_text.h: smooth text for the watch UI (fonts from make_fonts.py -> ui_fonts.h).
//
// Each glyph stores 16 levels of coverage per pixel. A line of text is drawn in strips of UI_STRIP rows: each strip
// is filled with the background colour, the glyphs are blended in (text colour over background), and the strip is
// sent to the screen in one transfer. So text is anti-aliased like the Figma storyboard, a line takes a few ms, and
// redrawing a box (the clock, a countdown) also clears what was there before, with no flicker.
#pragma once
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

typedef struct { uint32_t off; uint8_t w, h, adv; int8_t xo, yo; } UiGlyph;   // yo: top of the box vs the baseline
// xc / xg: the Chinese and Tamil glyphs (sorted codes and their glyphs; nx of them), after the ASCII range.
typedef struct {
  const uint8_t* bits; const UiGlyph* g; uint8_t first, last, ascent, descent;
  const uint16_t* xc; const UiGlyph* xg; uint16_t nx;
} UiFont;

// Every string drawn goes through uiTr (ui_lang.h): English words come out in the watch's language.
const char* uiTr(const char* s);

enum { UI_LEFT = 0, UI_CENTER = 1, UI_RIGHT = 2 };

#define UI_MAX_W  410
#define UI_STRIP  16
static uint16_t ui_strip[UI_MAX_W * UI_STRIP];

static inline uint16_t uiBlend(uint16_t bg, uint16_t fg, uint8_t a) {   // a = 0..15
  if (a == 0) return bg;
  if (a >= 15) return fg;
  int r = ((bg >> 11) * (15 - a) + (fg >> 11) * a) / 15;
  int g = (((bg >> 5) & 63) * (15 - a) + ((fg >> 5) & 63) * a) / 15;
  int b = ((bg & 31) * (15 - a) + (fg & 31) * a) / 15;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

// The next character of a UTF-8 string (Chinese, and Tamil private codes, are 3 bytes); p moves past it.
static inline uint32_t uiNextChar(const char*& p) {
  uint8_t c = (uint8_t)*p++;
  if (c < 0x80) return c;
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
  uint32_t cp = c & (0x3F >> n);
  for (int i = 0; i < n && (*p & 0xC0) == 0x80; i++) cp = (cp << 6) | (*p++ & 0x3F);
  return cp;
}

static inline const UiGlyph* uiGlyph(const UiFont& f, uint32_t c) {
  if (c >= 0x80) {                                   // binary search of the Chinese / Tamil glyphs
    int lo = 0, hi = (int)f.nx - 1;
    while (lo <= hi) {
      int mid = (lo + hi) / 2;
      if (f.xc[mid] == c) return &f.xg[mid];
      if (f.xc[mid] < c) lo = mid + 1; else hi = mid - 1;
    }
    c = '?';
  }
  if (c < f.first || c > f.last) c = (f.first <= '?' && f.last >= '?') ? '?' : f.first;
  return &f.g[c - f.first];
}

static int uiTextWidth(const UiFont& f, const char* s) {
  s = uiTr(s);
  int w = 0;
  while (*s) w += uiGlyph(f, uiNextChar(s))->adv;
  return w;
}

static int uiLineHeight(const UiFont& f) { return f.ascent + f.descent; }

// Draw s inside the box [bx, bx + bw) x [baseline - ascent, baseline + descent), aligned in it. The whole box is
// painted (background where there is no text). bw <= 0: the box is just the text's own width at x = bx.
static void uiTextBox(Arduino_GFX* gfx, const UiFont& f, const char* s, int bx, int bw, int baseline, int align,
                      uint16_t fg, uint16_t bg) {
  s = uiTr(s);
  int tw = uiTextWidth(f, s);
  if (bw <= 0) { bw = tw; }
  int x = align == UI_CENTER ? bx + (bw - tw) / 2 : align == UI_RIGHT ? bx + bw - tw : bx;
  if (bx < 0) { bw += bx; bx = 0; }
  if (bx + bw > UI_MAX_W) bw = UI_MAX_W - bx;
  if (bw <= 0) return;
  // The CO5300 only takes windows that start on an even pixel and are an even number of pixels wide and tall.
  // An odd width shifts every row by one pixel against the last, so text comes out slanted (like italics).
  if (bx & 1) { bx--; bw++; }
  if (bw & 1) bw++;                                  // bx is even and UI_MAX_W is even, so this still fits
  uint16_t pal[16];
  for (int a = 0; a < 16; a++) pal[a] = uiBlend(bg, fg, a);
  int asc = f.ascent, desc = f.descent;               // Tamil letters may reach a little past the line: grow the box
  for (const char* p = s; *p;) {
    uint32_t c = uiNextChar(p);
    if (c < 0x80) continue;
    const UiGlyph* g = uiGlyph(f, c);
    asc = max(asc, -(int)g->yo); desc = max(desc, (int)g->h + g->yo);
  }
  int top = baseline - asc, h = asc + desc;
  if (top & 1) { top--; h++; }
  if (h & 1) h++;
  for (int y0 = 0; y0 < h; y0 += UI_STRIP) {
    int rows = min(UI_STRIP, h - y0);
    for (int i = 0; i < bw * rows; i++) ui_strip[i] = bg;
    int pen = x;
    for (const char* p = s; *p;) {
      const UiGlyph* g = uiGlyph(f, uiNextChar(p));
      int gx0 = pen + g->xo, gy0 = baseline + g->yo;        // glyph box on the screen
      int stride = (g->w + 1) / 2;
      for (int r = 0; r < rows; r++) {
        int gy = top + y0 + r - gy0;
        if (gy < 0 || gy >= g->h) continue;
        const uint8_t* row = f.bits + g->off + gy * stride;
        uint16_t* out = ui_strip + r * bw;
        for (int gx = 0; gx < g->w; gx++) {
          int sx = gx0 + gx - bx;
          if (sx < 0 || sx >= bw) continue;
          uint8_t a = (row[gx >> 1] >> ((gx & 1) ? 0 : 4)) & 0x0F;
          if (a) out[sx] = pal[a];
        }
      }
      pen += g->adv;
    }
    gfx->draw16bitRGBBitmap(bx, top + y0, ui_strip, bw, rows);
  }
}

// A filled rounded rectangle (r = w / 2 = h / 2 for a circle) with smooth (anti-aliased) edges, drawn in even-sized
// strips like the text. The library's own fillRoundRect / fillCircle draw many thin lines, which this screen shows
// as stray lines and jagged edges. bg = the colour around the shape. split >= 0: pixels left of x = split use c,
// the rest c2 (a level bar in one pass).
static void uiShape(Arduino_GFX* gfx, int x, int y, int w, int h, int r, uint16_t c, uint16_t bg,
                    int split = -1, uint16_t c2 = 0) {
  int bx = x & ~1, by = y & ~1;
  int bw = ((x + w + 1) & ~1) - bx, bh = ((y + h + 1) & ~1) - by;
  if (bx < 0 || bx + bw > UI_MAX_W || bw <= 0 || bh <= 0) return;
  float cx = x + w * 0.5f, cy = y + h * 0.5f, hx = w * 0.5f - r, hy = h * 0.5f - r;
  uint16_t pal1[16], pal2[16];
  for (int a = 0; a < 16; a++) { pal1[a] = uiBlend(bg, c, a); pal2[a] = uiBlend(bg, c2, a); }
  for (int y0 = 0; y0 < bh; y0 += UI_STRIP) {
    int rows = min(UI_STRIP, bh - y0);
    for (int ry = 0; ry < rows; ry++) {
      float qy = fabsf(by + y0 + ry + 0.5f - cy) - hy;
      uint16_t* out = ui_strip + ry * bw;
      for (int sx = 0; sx < bw; sx++) {
        int px = bx + sx;
        float qx = fabsf(px + 0.5f - cx) - hx;
        float d;                                     // distance outside the shape's edge (< 0 inside)
        if (qx > 0 && qy > 0) d = sqrtf(qx * qx + qy * qy) - r;
        else d = (qx > qy ? qx : qy) - r;
        float cov = 0.5f - d;
        int a = cov <= 0 ? 0 : cov >= 1 ? 15 : (int)(cov * 15 + 0.5f);
        out[sx] = (split >= 0 && px >= split) ? pal2[a] : pal1[a];
      }
    }
    gfx->draw16bitRGBBitmap(bx, by + y0, ui_strip, bw, rows);
  }
}

// The same rounded rectangle with an edge of `border` px in colour bc, drawn in one pass. (Two uiShape calls on top
// of each other leave specks: the inner shape's square corners poke out past the outer shape's rounded ones.)
static void uiShapeEdged(Arduino_GFX* gfx, int x, int y, int w, int h, int r, uint16_t c, uint16_t bg, int border,
                         uint16_t bc) {
  int bx = x & ~1, by = y & ~1;
  int bw = ((x + w + 1) & ~1) - bx, bh = ((y + h + 1) & ~1) - by;
  if (bx < 0 || bx + bw > UI_MAX_W || bw <= 0 || bh <= 0) return;
  float cx = x + w * 0.5f, cy = y + h * 0.5f, hx = w * 0.5f - r, hy = h * 0.5f - r;
  uint16_t edge[16];
  for (int a = 0; a < 16; a++) edge[a] = uiBlend(bg, bc, a);
  for (int y0 = 0; y0 < bh; y0 += UI_STRIP) {
    int rows = min(UI_STRIP, bh - y0);
    for (int ry = 0; ry < rows; ry++) {
      float qy = fabsf(by + y0 + ry + 0.5f - cy) - hy;
      uint16_t* out = ui_strip + ry * bw;
      for (int sx = 0; sx < bw; sx++) {
        float qx = fabsf(bx + sx + 0.5f - cx) - hx;
        float d;
        if (qx > 0 && qy > 0) d = sqrtf(qx * qx + qy * qy) - r;
        else d = (qx > qy ? qx : qy) - r;
        float co = 0.5f - d, ci = 0.5f - (d + border);      // coverage of the outer edge, and of the inside
        int ao = co <= 0 ? 0 : co >= 1 ? 15 : (int)(co * 15 + 0.5f);
        int ai = ci <= 0 ? 0 : ci >= 1 ? 15 : (int)(ci * 15 + 0.5f);
        out[sx] = uiBlend(edge[ao], c, ai);
      }
    }
    gfx->draw16bitRGBBitmap(bx, by + y0, ui_strip, bw, rows);
  }
}

static inline void uiDisc(Arduino_GFX* gfx, int cx, int cy, int rad, uint16_t c, uint16_t bg) {
  uiShape(gfx, cx - rad, cy - rad, 2 * rad, 2 * rad, rad, c, bg);
}

// Text with its own width as the box (draws only behind the text).
static inline void uiText(Arduino_GFX* gfx, const UiFont& f, const char* s, int x, int baseline, uint16_t fg,
                          uint16_t bg) {
  uiTextBox(gfx, f, s, x, 0, baseline, UI_LEFT, fg, bg);
}

// Centred on the screen (or on [bx, bx + bw)), drawing only behind the text.
static inline void uiTextCentered(Arduino_GFX* gfx, const UiFont& f, const char* s, int baseline, uint16_t fg,
                                  uint16_t bg, int bx = 0, int bw = UI_MAX_W) {
  int tw = uiTextWidth(f, s);
  uiTextBox(gfx, f, s, bx + (bw - tw) / 2, 0, baseline, UI_LEFT, fg, bg);
}
