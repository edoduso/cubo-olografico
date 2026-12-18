// =============================================================================
//  core/gfx.cpp — Primitive di disegno e motore del testo
// =============================================================================
#include "gfx.h"

namespace core {

// -----------------------------------------------------------------------------
//  Matematica condivisa
// -----------------------------------------------------------------------------
float fsin(float x) {
  // Riporta x in [-π, π] e usa un'approssimazione parabolica raffinata
  // (errore < 0,001): più che sufficiente per animazioni a 240 pixel.
  const float PI_F = 3.14159265f, TWO_PI = 6.2831853f;
  x -= TWO_PI * (float)(int32_t)(x / TWO_PI);
  if (x > PI_F) x -= TWO_PI;
  if (x < -PI_F) x += TWO_PI;
  const float B = 4.0f / PI_F, C = -4.0f / (PI_F * PI_F);
  float y = B * x + C * x * (x < 0 ? -x : x);
  return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static inline float fabsf_(float v) { return v < 0 ? -v : v; }
static inline int16_t iround(float v) { return (int16_t)(v < 0 ? v - 0.5f : v + 0.5f); }

uint16_t dim(uint16_t c, uint8_t level) {
  uint16_t r = ((c >> 11) & 0x1F) * level / 255;
  uint16_t g = ((c >> 5) & 0x3F) * level / 255;
  uint16_t b = (c & 0x1F) * level / 255;
  return (r << 11) | (g << 5) | b;
}

// -----------------------------------------------------------------------------
//  Tela 1-bit
// -----------------------------------------------------------------------------
void MonoCanvas::fillRect(int16_t x, int16_t y, int16_t rw, int16_t rh) {
  for (int16_t j = y; j < y + rh; j++)
    for (int16_t i = x; i < x + rw; i++) set(i, j);
}

void MonoCanvas::fillCircle(int16_t cx, int16_t cy, int16_t r) {
  for (int16_t dy = -r; dy <= r; dy++)
    for (int16_t dx = -r; dx <= r; dx++)
      if (dx * dx + dy * dy <= r * r) set(cx + dx, cy + dy);
}

void MonoCanvas::thickLine(float x0, float y0, float x1, float y1, float width) {
  // Linea spessa = sequenza di cerchietti: estremi arrotondati come un pennarello.
  float dx = x1 - x0, dy = y1 - y0;
  float len = fabsf_(dx) > fabsf_(dy) ? fabsf_(dx) : fabsf_(dy);
  int16_t steps = (int16_t)len + 1;
  int16_t r = iround(width / 2);
  for (int16_t i = 0; i <= steps; i++) {
    float t = (float)i / steps;
    fillCircle(iround(x0 + dx * t), iround(y0 + dy * t), r);
  }
}

void MonoCanvas::push(Sink &out, int16_t x, int16_t y, uint16_t fg, uint16_t bg) const {
  // Riga per riga: un buffer di 240 pixel basta e resta sullo stack.
  uint16_t line[SCREEN];
  for (int16_t j = 0; j < h; j++) {
    const uint8_t *row = buf + j * stride();
    for (int16_t i = 0; i < w; i++) line[i] = (row[i >> 3] & (0x80 >> (i & 7))) ? fg : bg;
    out.pushRgb(x, y + j, w, 1, line);
  }
}

// -----------------------------------------------------------------------------
//  Tela RGB565
// -----------------------------------------------------------------------------
void RgbCanvas::fillRect(int16_t x, int16_t y, int16_t rw, int16_t rh, uint16_t c) {
  for (int16_t j = y; j < y + rh; j++)
    for (int16_t i = x; i < x + rw; i++) set(i, j, c);
}

void RgbCanvas::fillCircle(float cx, float cy, float r, uint16_t c) {
  int16_t x0 = (int16_t)(cx - r - 1), x1 = (int16_t)(cx + r + 1);
  int16_t y0 = (int16_t)(cy - r - 1), y1 = (int16_t)(cy + r + 1);
  float r2 = r * r;
  for (int16_t y = y0; y <= y1; y++)
    for (int16_t x = x0; x <= x1; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      if (dx * dx + dy * dy <= r2) set(x, y, c);
    }
}

void RgbCanvas::thickLine(float x0, float y0, float x1, float y1, float width, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0;
  float len = fabsf_(dx) > fabsf_(dy) ? fabsf_(dx) : fabsf_(dy);
  int16_t steps = (int16_t)(len * 2) + 1;
  for (int16_t i = 0; i <= steps; i++) {
    float t = (float)i / steps;
    fillCircle(x0 + dx * t, y0 + dy * t, width / 2, c);
  }
}

// -----------------------------------------------------------------------------
//  Testo
// -----------------------------------------------------------------------------
bool findGlyph(const HFont &f, uint8_t code, HGlyph &out) {
  // Ricerca binaria: i glifi sono ordinati per codice.
  int16_t lo = 0, hi = (int16_t)f.count - 1;
  while (lo <= hi) {
    int16_t mid = (lo + hi) >> 1;
    HGlyph g;
    HF_MEMCPY(&g, &f.glyphs[mid], sizeof(HGlyph));
    if (g.code == code) {
      out = g;
      return true;
    }
    if (g.code < code) lo = mid + 1;
    else hi = mid - 1;
  }
  return false;
}

int16_t textWidth(const HFont &f, const char *s) {
  int16_t w = 0;
  HGlyph g;
  for (; *s; s++)
    if (findGlyph(f, (uint8_t)*s, g)) w += g.adv;
  return w;
}

static void drawGlyph(MonoCanvas &cv, const HFont &f, const HGlyph &g, int16_t x, int16_t y) {
  uint32_t bit = g.off;
  for (uint16_t j = 0; j < g.h; j++) {
    for (uint16_t i = 0; i < g.w; i++, bit++) {
      if (HF_READ_BYTE(&f.bits[bit >> 3]) & (0x80 >> (bit & 7))) cv.set(x + g.xo + i, y + g.yo + j);
    }
  }
}

void drawText(MonoCanvas &cv, const HFont &f, const char *s, int16_t x, int16_t baseline,
              uint32_t seed, int8_t jitter) {
  HGlyph g;
  for (uint16_t i = 0; s[i]; i++) {
    if (!findGlyph(f, (uint8_t)s[i], g)) continue;
    int16_t dx = 0, dy = 0;
    if (jitter) {
      uint32_t h = mix(seed, i + 1);
      dx = (int16_t)(h % (2 * jitter + 1)) - jitter;
      dy = (int16_t)((h >> 8) % (2 * jitter + 1)) - jitter;
    }
    drawGlyph(cv, f, g, x + dx, baseline + dy);
    x += g.adv;
  }
}

void drawTextCentered(MonoCanvas &cv, const HFont &f, const char *s, int16_t cx, int16_t baseline,
                      uint32_t seed, int8_t jitter) {
  drawText(cv, f, s, cx - textWidth(f, s) / 2, baseline, seed, jitter);
}

void fitText(const HFont &f, char *s, int16_t maxW) {
  uint16_t n = (uint16_t)strlen(s);
  if (textWidth(f, s) <= maxW) return;
  while (n > 1) {
    s[--n] = 0;
    // rimuove anche lo spazio finale prima dei puntini
    while (n > 1 && s[n - 1] == ' ') s[--n] = 0;
    char tmp[96];
    if ((size_t)n + 3 > sizeof(tmp)) continue;
    memcpy(tmp, s, n);
    memcpy(tmp + n, "..", 3);
    if (textWidth(f, tmp) <= maxW) {
      memcpy(s, tmp, n + 3);
      return;
    }
  }
}

static uint8_t upperLatin1(uint8_t c) {
  if (c >= 'a' && c <= 'z') return c - 32;
  if (c >= 0xE0 && c <= 0xFE && c != 0xF7) return c - 32;
  return c;
}

void utf8ToLatin1(const char *in, char *out, uint16_t cap, bool upper) {
  uint16_t o = 0;
  const uint8_t *p = (const uint8_t *)in;
  auto put = [&](uint8_t c) {
    if (o + 1 < cap) out[o++] = upper ? upperLatin1(c) : c;
  };
  while (*p) {
    uint8_t c = *p;
    if (c < 0x80) {
      put(c);
      p++;
    } else if ((c & 0xE0) == 0xC0 && p[1]) {          // 2 byte: Latin-1 diretto
      uint16_t cp = ((c & 0x1F) << 6) | (p[1] & 0x3F);
      if (cp <= 0xFF) put((uint8_t)cp);
      p += 2;
    } else if ((c & 0xF0) == 0xE0 && p[1] && p[2]) {  // 3 byte: punteggiatura tipografica
      uint16_t cp = ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
      if (cp == 0x2018 || cp == 0x2019) put('\'');
      else if (cp == 0x201C || cp == 0x201D) put('"');
      else if (cp == 0x2026) { put('.'); put('.'); put('.'); }
      else if (cp == 0x2013 || cp == 0x2014) put('-');
      else if (cp == 0x2764 || cp == 0x2665) put(0x7F);   // ❤ → glifo cuore dei font

      // altri simboli (emoji BMP, frecce…) ignorati
      p += 3;
    } else {                                           // 4 byte (emoji) o byte spuri
      p++;
      while ((*p & 0xC0) == 0x80) p++;
    }
  }
  out[o] = 0;
}

}  // namespace core
