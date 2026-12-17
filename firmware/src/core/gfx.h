// =============================================================================
//  core/gfx.h — Tele di disegno (1-bit e RGB565), testo a mano, uscita video
// -----------------------------------------------------------------------------
//  Le schermate non disegnano mai direttamente sul display: compongono piccole
//  tele in RAM e poi le "spingono" in un colpo solo. Niente sfarfallio e,
//  soprattutto, lo stesso codice gira identico nel simulatore del browser.
// =============================================================================
#pragma once

#include "hal.h"
#include "../../include/hfont.h"

namespace core {

constexpr int16_t SCREEN = 240;

// Palette (RGB565). Il nero è trasparente nel prisma: tutto è luce su nero.
namespace col {
constexpr uint16_t BLACK = 0x0000;
constexpr uint16_t INK = 0xFFFF;      // bianco "pennarello"
constexpr uint16_t GREY = 0x9CD3;     // testo secondario (#9A9A9A)
constexpr uint16_t ACCENT = 0xFEAD;   // giallo lucciola (#FFD66E)
constexpr uint16_t SUN = 0xFE47;      // sole (#FFC83C)
constexpr uint16_t MOON = 0xF79A;     // luna (#F4F0D2)
constexpr uint16_t CLOUD = 0xD6BB;    // nuvola chiara (#D2D7DC)
constexpr uint16_t CLOUD2 = 0x8C92;   // nuvola scura (#8C9296)
constexpr uint16_t RAIN = 0x5DBF;     // pioggia (#5AB4FF)
constexpr uint16_t BOLT = 0xFFE6;     // fulmine
}  // namespace col

// -----------------------------------------------------------------------------
//  Uscita video: implementata dal display reale e dal framebuffer del simulatore
// -----------------------------------------------------------------------------
class Sink {
 public:
  virtual ~Sink() = default;
  virtual void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) = 0;
  // Una riga (o un blocco) di pixel RGB565 in ordine naturale.
  virtual void pushRgb(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) = 0;
};

// -----------------------------------------------------------------------------
//  Tela 1-bit: testo e scritte (7,2 KB a tutto schermo)
// -----------------------------------------------------------------------------
struct MonoCanvas {
  int16_t w = 0, h = 0;
  uint8_t *buf = nullptr;   // w*h/8 byte, righe allineate al byte

  int16_t stride() const { return (w + 7) >> 3; }
  uint32_t bytes() const { return (uint32_t)stride() * h; }
  void clear() { memset(buf, 0, bytes()); }
  void set(int16_t x, int16_t y) {
    if ((uint16_t)x < (uint16_t)w && (uint16_t)y < (uint16_t)h)
      buf[y * stride() + (x >> 3)] |= 0x80 >> (x & 7);
  }
  bool get(int16_t x, int16_t y) const {
    return buf[y * stride() + (x >> 3)] & (0x80 >> (x & 7));
  }
  void fillRect(int16_t x, int16_t y, int16_t rw, int16_t rh);
  void fillCircle(int16_t cx, int16_t cy, int16_t r);
  void thickLine(float x0, float y0, float x1, float y1, float width);
  // Invia la tela allo schermo in (x, y): bit acceso = fg, spento = bg.
  void push(Sink &out, int16_t x, int16_t y, uint16_t fg, uint16_t bg) const;
};

// -----------------------------------------------------------------------------
//  Tela a colori RGB565: icone meteo animate (56×56 = 6,3 KB)
// -----------------------------------------------------------------------------
struct RgbCanvas {
  int16_t w = 0, h = 0;
  uint16_t *buf = nullptr;

  void clear(uint16_t c = col::BLACK) {
    for (int32_t i = 0, n = (int32_t)w * h; i < n; i++) buf[i] = c;
  }
  void set(int16_t x, int16_t y, uint16_t c) {
    if ((uint16_t)x < (uint16_t)w && (uint16_t)y < (uint16_t)h) buf[y * w + x] = c;
  }
  void fillRect(int16_t x, int16_t y, int16_t rw, int16_t rh, uint16_t c);
  void fillCircle(float cx, float cy, float r, uint16_t c);
  void thickLine(float x0, float y0, float x1, float y1, float width, uint16_t c);
  void push(Sink &out, int16_t x, int16_t y) const { out.pushRgb(x, y, w, h, buf); }
};

// Scala la luminosità di un colore (0-255): serve per scintillii e dissolvenze.
uint16_t dim(uint16_t c, uint8_t level);

// -----------------------------------------------------------------------------
//  Testo (stringhe Latin-1). jitter > 0 = effetto "tremolante": ogni lettera
//  si sposta di ±jitter pixel, in modo diverso per ogni valore di seed.
// -----------------------------------------------------------------------------
bool findGlyph(const HFont &f, uint8_t code, HGlyph &out);
int16_t textWidth(const HFont &f, const char *s);
void drawText(MonoCanvas &cv, const HFont &f, const char *s, int16_t x, int16_t baseline,
              uint32_t seed = 0, int8_t jitter = 0);
void drawTextCentered(MonoCanvas &cv, const HFont &f, const char *s, int16_t cx, int16_t baseline,
                      uint32_t seed = 0, int8_t jitter = 0);

// Taglia una stringa con ".." finché non sta in maxW pixel.
void fitText(const HFont &f, char *s, int16_t maxW);

// Converte UTF-8 → Latin-1 (accenti italiani inclusi). Le emoji vengono scartate,
// le virgolette tipografiche semplificate. upper=true → tutto maiuscolo.
void utf8ToLatin1(const char *in, char *out, uint16_t cap, bool upper);

}  // namespace core
