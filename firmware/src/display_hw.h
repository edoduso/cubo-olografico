// =============================================================================
//  display_hw.h — Display reale del cubo (ST7789 via Arduino_GFX)
// =============================================================================
#pragma once
#include <Arduino_GFX_Library.h>

#include "core/gfx.h"

namespace hw {

// Pinout HelloCubic-Lite
constexpr int8_t PIN_DC = 0;
constexpr int8_t PIN_RST = 2;
constexpr int8_t PIN_BACKLIGHT = 5;   // attivo BASSO
constexpr uint32_t SPI_HZ = 40000000;

void displayBegin(uint8_t rotation);   // rotazione Arduino_GFX (4 = specchiata, per il prisma)
void setRotation(uint8_t rotation);
void setBrightness(uint8_t percent);   // 0-100
Arduino_GFX *gfx();

// Uscita usata dal codice condiviso (core::Sink) verso il display reale.
class DisplaySink : public core::Sink {
 public:
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override;
  void pushRgb(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) override;
};

DisplaySink &sink();

}  // namespace hw
