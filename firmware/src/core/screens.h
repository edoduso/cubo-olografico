// =============================================================================
//  core/screens.h — Schermate disegnate dal codice (non da file immagine)
// -----------------------------------------------------------------------------
//  Ogni schermata riceve un blocco di memoria dal chiamante (BUF_BYTES): sul
//  cubo viene allocato solo mentre la schermata è visibile, così la RAM resta
//  libera per le GIF; nel simulatore è un array statico.
//
//  Griglia verticale comune (240 px):
//     14–44  riga di servizio (data / avviso messaggio)
//     48–148 ora (cifre a mano, tremolanti)
//    160–230 meteo: icona animata + temperatura + descrizione
// =============================================================================
#pragma once
#include "gfx.h"
#include "weather_icons.h"

namespace core {

struct ClockInfo {
  bool timeValid = false;
  uint8_t hh = 0, mm = 0;
  uint8_t wday = 0, mday = 1, mon = 0;   // wday 0 = domenica, mon 0 = gennaio
  bool wxValid = false;
  int8_t temp = 0;
  uint8_t wmo = 0;
  bool isDay = true;
  bool msgActive = false;                // c'è un messaggio di Edo da leggere
};

// -----------------------------------------------------------------------------
class ClockScreen {
 public:
  static constexpr uint32_t BUF_BYTES = 240 * 100 / 8 + 240 * 30 / 8 + 152 * 64 / 8 + ICON * ICON * 2;
  void begin(Sink &out, uint8_t *mem);
  void update(Sink &out, const ClockInfo &info, uint32_t ms);

 private:
  void drawTime(Sink &out, const ClockInfo &info, uint32_t frame);
  void drawServiceLine(Sink &out, const ClockInfo &info, bool showMessage);
  void drawWeatherText(Sink &out, const ClockInfo &info);

  MonoCanvas timeCv_, lineCv_, wxCv_;
  RgbCanvas iconCv_;
  int16_t groupX_ = 0;       // x del gruppo meteo centrato
  uint32_t lastFrame_ = 0xFFFFFFFF, lastIcon_ = 0;
  int16_t lastMinute_ = -1, lastLineKey_ = -1, lastWxKey_ = -1;
};

// -----------------------------------------------------------------------------
//  Messaggio a tutto schermo, scritto a mano e tremolante (come le GIF).
//  Il testo è Latin-1 maiuscolo; "|" forza un a capo.
// -----------------------------------------------------------------------------
class MessageScreen {
 public:
  static constexpr uint32_t BUF_BYTES = 240 * 240 / 8 + 240 * 32 / 8;
  void begin(Sink &out, uint8_t *mem, const char *text, const char *signature);
  void update(Sink &out, uint32_t ms);

 private:
  void layout(const char *text, bool hasSignature);
  MonoCanvas cv_, sigCv_;
  const HFont *font_ = nullptr;
  char lines_[6][48];
  uint8_t nLines_ = 0;
  int16_t baseline0_ = 0, step_ = 0;
  int8_t jitter_ = 1;
  bool hasSig_ = false;
  bool sigDrawn_ = false;
  uint32_t lastFrame_ = 0xFFFFFFFF;
};

// -----------------------------------------------------------------------------
//  Configurazione Wi-Fi: saluto, istruzioni e QR code che collega all'hotspot.
// -----------------------------------------------------------------------------
class SetupScreen {
 public:
  static constexpr uint32_t BUF_BYTES = 240 * 122 / 8 + 104 * 104 / 8 + 140;
  void draw(Sink &out, uint8_t *mem, const char *apName);
};

// Schermata di servizio semplice: titolo a mano + una riga (avvio, aggiornamento).
void drawStatus(Sink &out, uint8_t *mem /* MessageScreen::BUF_BYTES */, const char *title,
                const char *line);

}  // namespace core
