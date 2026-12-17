// =============================================================================
//  core/weather_icons.h — Codici meteo WMO → icona animata + testo italiano
// =============================================================================
#pragma once
#include "gfx.h"

namespace core {

enum class Wx : uint8_t { Clear, Partly, Cloudy, Fog, Drizzle, Rain, Snow, Thunder, Unknown };

Wx wxFromWmo(uint8_t wmo);
// Descrizione breve (max ~14 caratteri, Latin-1) per stare sotto la temperatura.
const char *wxDescription(uint8_t wmo);

constexpr int16_t ICON = 56;   // lato della tela dell'icona

// Disegna l'icona al tempo tMs (ms): la funzione è pura, quindi lo stesso istante
// produce sempre lo stesso fotogramma, sul cubo come nel simulatore.
void drawWeatherIcon(RgbCanvas &cv, Wx kind, bool night, uint32_t tMs);

}  // namespace core
