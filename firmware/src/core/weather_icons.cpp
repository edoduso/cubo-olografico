// =============================================================================
//  core/weather_icons.cpp — Icone meteo animate (56×56 px)
// -----------------------------------------------------------------------------
//  Animazioni lente e discrete, pensate per un oggetto sul comodino:
//    sole: raggi che ruotano e "respirano" · luna: stelline che brillano
//    nuvole: deriva leggera · pioggia/neve: gocce e fiocchi che cadono
//    temporale: lampo ogni qualche secondo · nebbia: banchi che scorrono
// =============================================================================
#include "weather_icons.h"

namespace core {

Wx wxFromWmo(uint8_t c) {
  if (c <= 1) return Wx::Clear;
  if (c == 2) return Wx::Partly;
  if (c == 3) return Wx::Cloudy;
  if (c == 45 || c == 48) return Wx::Fog;
  if (c >= 51 && c <= 57) return Wx::Drizzle;
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return Wx::Rain;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return Wx::Snow;
  if (c >= 95) return Wx::Thunder;
  return Wx::Unknown;
}

const char *wxDescription(uint8_t c) {
  switch (c) {
    case 0: return "Sereno";
    case 1: return "Quasi sereno";
    case 2: return "Poco nuvoloso";
    case 3: return "Nuvoloso";
    case 45: case 48: return "Nebbia";
    case 51: case 53: case 55: return "Pioggerella";
    case 56: case 57: return "Gelicidio";
    case 61: case 63: return "Pioggia";
    case 65: return "Pioggia forte";
    case 66: case 67: return "Gelicidio";
    case 71: case 73: return "Neve";
    case 75: return "Neve forte";
    case 77: return "Nevischio";
    case 80: case 81: return "Rovesci";
    case 82: return "Rovesci forti";
    case 85: case 86: return "Rovesci di neve";
    case 95: return "Temporale";
    case 96: case 99: return "Grandine";
    default: return "";
  }
}

namespace {

constexpr float C = ICON / 2.0f;   // centro della tela

void sun(RgbCanvas &cv, float cx, float cy, float s, uint32_t t) {
  float spin = t * 0.0004f;                       // ~1 giro ogni 16 s
  float pulse = 1.0f + 0.08f * fsin(t * 0.003f);  // raggi che respirano
  for (uint8_t i = 0; i < 8; i++) {
    float a = spin + i * 0.785398f;
    float c = fcos(a), sn = fsin(a);
    cv.thickLine(cx + c * s * 0.34f, cy + sn * s * 0.34f, cx + c * s * 0.48f * pulse,
                 cy + sn * s * 0.48f * pulse, s * 0.07f, col::SUN);
  }
  cv.fillCircle(cx, cy, s * 0.24f, col::SUN);
}

void moon(RgbCanvas &cv, float cx, float cy, float s) {
  cv.fillCircle(cx, cy, s * 0.27f, col::MOON);
  cv.fillCircle(cx + s * 0.13f, cy - s * 0.09f, s * 0.23f, col::BLACK);   // la falce
}

void stars(RgbCanvas &cv, uint32_t t) {
  // Tre stelline/lucciole che brillano a ritmi diversi.
  const float pos[3][2] = {{44, 14}, {12, 40}, {46, 42}};
  for (uint8_t i = 0; i < 3; i++) {
    float b = 0.5f + 0.5f * fsin(t * 0.0025f + i * 2.1f);
    uint16_t c = dim(col::ACCENT, (uint8_t)(60 + 195 * b));
    cv.fillCircle(pos[i][0], pos[i][1], 1.2f + 0.8f * b, c);
  }
}

void cloud(RgbCanvas &cv, float cx, float cy, float s, uint16_t c, float pad = 0) {
  cv.fillRect((int16_t)(cx - s * 0.42f - pad), (int16_t)(cy + s * 0.02f - pad),
              (int16_t)(s * 0.84f + 2 * pad), (int16_t)(s * 0.24f + 2 * pad), c);
  cv.fillCircle(cx - s * 0.24f, cy + s * 0.06f, s * 0.20f + pad, c);
  cv.fillCircle(cx + s * 0.02f, cy - s * 0.06f, s * 0.28f + pad, c);
  cv.fillCircle(cx + s * 0.28f, cy + s * 0.08f, s * 0.18f + pad, c);
  // base arrotondata
  cv.fillCircle(cx - s * 0.42f, cy + s * 0.14f, s * 0.12f + pad, c);
  cv.fillCircle(cx + s * 0.42f, cy + s * 0.14f, s * 0.12f + pad, c);
}

// Precipitazione in loop: ogni elemento cade dall'alto della zona e ricomincia.
void fall(RgbCanvas &cv, uint32_t t, uint8_t n, float speed, Wx kind) {
  for (uint8_t i = 0; i < n; i++) {
    float x = 12 + i * (32.0f / (n > 1 ? n - 1 : 1));
    float phase = (float)((i * 37) % 23);
    float y = 31 + (float)(((uint32_t)(t * speed) + (uint32_t)(phase * 10)) % 230) / 10.0f;
    if (kind == Wx::Snow) {
      float sway = 2.0f * fsin(t * 0.002f + i);
      cv.fillCircle(x + sway, y, 1.8f, col::INK);
    } else if (kind == Wx::Drizzle) {
      cv.fillCircle(x, y, 1.2f, col::RAIN);
    } else {
      cv.thickLine(x + 1.5f, y, x - 0.5f, y + 5, 1.8f, col::RAIN);
    }
  }
}

}  // namespace

void drawWeatherIcon(RgbCanvas &cv, Wx kind, bool night, uint32_t t) {
  cv.clear();
  const float drift = 1.5f * fsin(t * 0.0012f);   // deriva lenta delle nuvole
  switch (kind) {
    case Wx::Clear:
      if (night) {
        moon(cv, C - 2, C, 48);
        stars(cv, t);
      } else {
        sun(cv, C, C, 52, t);
      }
      break;

    case Wx::Partly:
      if (night) moon(cv, 21, 19, 36);
      else sun(cv, 21, 19, 36, t);
      cloud(cv, 31 + drift, 33, 36, col::BLACK, 2.5f);   // contorno nero: stacca la nuvola
      cloud(cv, 31 + drift, 33, 36, col::CLOUD);
      break;

    case Wx::Cloudy:
      cloud(cv, 34 - drift, 22, 30, col::CLOUD2);
      cloud(cv, 24 + drift, 33, 40, col::BLACK, 2.5f);
      cloud(cv, 24 + drift, 33, 40, col::CLOUD);
      break;

    case Wx::Fog:
      for (uint8_t i = 0; i < 4; i++) {
        float off = 4.0f * fsin(t * 0.0015f + i * 1.3f);
        float y = 16 + i * 8.5f;
        float half = (i % 2) ? 17 : 21;
        cv.thickLine(C - half + off, y, C + half + off, y, 3.2f, col::CLOUD);
      }
      break;

    case Wx::Drizzle:
      fall(cv, t, 4, 0.018f, kind);
      cloud(cv, C + drift * 0.5f, 18, 42, col::CLOUD);
      break;

    case Wx::Rain:
      fall(cv, t, 5, 0.035f, kind);
      cloud(cv, C + drift * 0.5f, 18, 42, col::CLOUD);
      break;

    case Wx::Snow:
      fall(cv, t, 4, 0.012f, kind);
      cloud(cv, C + drift * 0.5f, 18, 42, col::CLOUD);
      break;

    case Wx::Thunder: {
      fall(cv, t, 3, 0.035f, Wx::Rain);
      uint32_t ph = t % 3200;                     // lampo doppio ogni 3,2 s
      bool flash = ph < 180 || (ph > 320 && ph < 420);
      if (flash) {
        cv.thickLine(30, 30, 24, 40, 3.0f, col::BOLT);
        cv.thickLine(24, 40, 31, 40, 3.0f, col::BOLT);
        cv.thickLine(31, 40, 25, 52, 3.0f, col::BOLT);
      }
      cloud(cv, C + drift * 0.5f, 18, 42, flash ? col::CLOUD : col::CLOUD2);
      break;
    }

    default:
      cloud(cv, C, C, 40, col::CLOUD2);
      break;
  }
}

}  // namespace core
