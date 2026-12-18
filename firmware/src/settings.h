// =============================================================================
//  settings.h — Impostazioni del cubo (/sys/config.json)
// -----------------------------------------------------------------------------
//  Si modificano dalla pagina web (riquadro JSON). Ogni campo ha un valore
//  predefinito, quindi un file incompleto non rompe nulla. Il canale ntfy e la
//  password NON sono nel codice: esistono solo nel file sul cubo.
// =============================================================================
#pragma once
#include <Arduino.h>

#include "core/player.h"

struct SpecialDate {
  // month 1-12 e day 1-31; month = EASTER_MONTH indica "pasqua" (data mobile, calcolata ogni anno)
  static constexpr uint8_t EASTER_MONTH = 13;
  uint8_t month = 0, day = 0;
  char text[120] = "";          // testo in UTF-8, "|" = a capo
};

struct Settings {
  // Identità
  char apName[32] = "Cubo-di-Silvi";     // hotspot di configurazione Wi-Fi
  char hostname[24] = "cubo";            // → http://cubo.local
  char otaPassword[32] = "cubo";
  char signature[24] = "Edo";            // firma sotto i messaggi a distanza
  char welcome[120] = "";                // messaggio al primo avvio a casa sua

  // Luogo e tempo
  float lat = 45.6391f, lon = 10.5078f;  // Collio di Vobarno
  char tz[48] = "CET-1CEST,M3.5.0,M10.5.0/3";

  // Display
  uint8_t rotation = 4;                  // 4 = specchiata (si legge dritto nel prisma)
  uint8_t brightnessDay = 80, brightnessNight = 12;
  uint8_t nightStart = 20, nightEnd = 7;

  // Ciclo
  core::PlayerConfig cycle;

  // Messaggi a distanza (ntfy)
  char ntfyServer[64] = "http://ntfy.sh";
  char ntfyTopic[64] = "";               // vuoto = funzione spenta
  uint16_t messageHours = 48;            // per quanto resta nel ciclo
  uint16_t takeoverSeconds = 300;        // a tutto schermo all'arrivo

  // Date speciali
  static constexpr uint8_t MAX_DATES = 16;
  SpecialDate dates[MAX_DATES];
  uint8_t nDates = 0;
};

extern Settings gSettings;

namespace settings {
bool load();
bool save();
String toJson();
bool fromJson(const String &json, String &error);
}  // namespace settings
