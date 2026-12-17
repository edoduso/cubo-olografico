// =============================================================================
//  hfont.h — Formato dei font bitmap "a mano" generati da tools/fonts_gen.py
// -----------------------------------------------------------------------------
//  Ogni glifo è una bitmap 1-bit (MSB first) memorizzata in un flusso continuo,
//  come nei font Adafruit GFX. Le coordinate xo/yo sono relative alla linea di
//  base: yo negativo = sopra la linea. I dati stanno in PROGMEM (flash).
// =============================================================================
#pragma once
#include "../src/core/hal.h"

struct HGlyph {
  uint16_t code;   // codice Latin-1 (0x20–0xFF)
  uint16_t w, h;   // dimensioni della bitmap
  int16_t  xo, yo; // offset dal punto di origine (linea di base)
  uint16_t adv;    // avanzamento orizzontale
  uint32_t off;    // posizione del primo bit nel flusso
};

struct HFont {
  const uint8_t *bits;
  const HGlyph  *glyphs;
  uint16_t count;
  int16_t  ascent;   // altezza delle maiuscole sopra la linea di base
  int16_t  lineH;    // interlinea consigliata
};
