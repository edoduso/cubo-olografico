// =============================================================================
//  core/hal.h — Astrazione minima della piattaforma per il codice condiviso
// -----------------------------------------------------------------------------
//  Tutto ciò che sta in src/core/ compila sia per l'ESP8266 (firmware) sia per
//  WebAssembly (simulatore nel browser) sia per il PC (test). Qui si nascondono
//  le uniche differenze: lettura dalla flash (PROGMEM) e funzioni matematiche.
// =============================================================================
#pragma once

#include <stdint.h>
#include <string.h>

#if defined(ARDUINO)
  #include <pgmspace.h>
  #define HF_READ_BYTE(p) pgm_read_byte(p)
  #define HF_MEMCPY(dst, src, n) memcpy_P((dst), (src), (n))
#else
  #ifndef PROGMEM
    #define PROGMEM
  #endif
  #define HF_READ_BYTE(p) (*(const uint8_t *)(p))
  #define HF_MEMCPY(dst, src, n) memcpy((dst), (src), (n))
#endif

namespace core {

// Seno/coseno propri (polinomio): stessi risultati su ESP8266, browser e PC,
// così animazioni e simulatore coincidono e non serve la libm nel WebAssembly.
float fsin(float x);
inline float fcos(float x) { return fsin(x + 1.5707963f); }

// Generatore pseudo-casuale deterministico (xorshift32).
struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed = 0x12345678u) : s(seed ? seed : 0x9E3779B9u) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  // intero in [lo, hi] (estremi inclusi)
  int32_t range(int32_t lo, int32_t hi) { return lo + (int32_t)(next() % (uint32_t)(hi - lo + 1)); }
};

// Hash rapido per derivare semi diversi da (frame, indice carattere, …).
inline uint32_t mix(uint32_t a, uint32_t b) {
  uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u + (a << 6) + (a >> 2));
  h ^= h >> 15;
  h *= 0x2C1B3C6Du;
  h ^= h >> 12;
  return h;
}

}  // namespace core
