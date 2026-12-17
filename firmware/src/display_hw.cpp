// =============================================================================
//  display_hw.cpp — Inizializzazione del pannello e retroilluminazione
// -----------------------------------------------------------------------------
//  La sequenza di inizializzazione è quella del produttore del pannello, come
//  ricostruita da Times-Z/GeekMagic-Open-Firmware (provata su questo modello):
//  l'init generico di Arduino_GFX su questo display dà colori/contrasto errati.
// =============================================================================
#include "display_hw.h"

#include <SPI.h>

namespace hw {

namespace {

// CS è collegato a massa: niente pin CS, e serve SPI_MODE3.
Arduino_HWSPI bus(PIN_DC, GFX_NOT_DEFINED, &SPI, true);
Arduino_ST7789 lcd(&bus, GFX_NOT_DEFINED, 0, true, 240, 240);
DisplaySink theSink;

void cmd(uint8_t c) { bus.writeCommand(c); }
void dat(uint8_t d) { bus.write(d); }

void vendorInit() {
  bus.beginWrite();
  cmd(0x11);                                   // sleep out
  delay(120);
  cmd(0xB2);                                   // porch
  dat(0x1F); dat(0x1F); dat(0x00); dat(0x33); dat(0x33);
  cmd(0x35); dat(0x00);                        // tearing effect
  cmd(0x36); dat(0x00);                        // MADCTL (poi la imposta setRotation)
  cmd(0x3A); dat(0x05);                        // RGB565
  cmd(0xB7); dat(0x00);
  cmd(0xBB); dat(0x36);
  cmd(0xC0); dat(0x2C);
  cmd(0xC2); dat(0x01);
  cmd(0xC3); dat(0x13);
  cmd(0xC4); dat(0x20);
  cmd(0xC6); dat(0x13);
  cmd(0xD6); dat(0xA1);
  cmd(0xD0); dat(0xA4); dat(0xA1);
  cmd(0xD6); dat(0xA1);
  static const uint8_t gp[] = {0xF0, 0x08, 0x0E, 0x09, 0x08, 0x04, 0x2F,
                               0x33, 0x45, 0x36, 0x13, 0x12, 0x2A, 0x2D};
  static const uint8_t gn[] = {0xF0, 0x0E, 0x12, 0x0C, 0x0A, 0x15, 0x2E,
                               0x32, 0x44, 0x39, 0x17, 0x18, 0x2B, 0x2F};
  cmd(0xE0); for (uint8_t v : gp) dat(v);      // gamma positiva
  cmd(0xE1); for (uint8_t v : gn) dat(v);      // gamma negativa
  cmd(0xE4); dat(0x1D); dat(0x00); dat(0x00);
  cmd(0x21);                                   // inversione (pannello IPS)
  cmd(0x29);                                   // display on
  bus.endWrite();
}

}  // namespace

void displayBegin(uint8_t rotation) {
  pinMode(PIN_BACKLIGHT, OUTPUT);
  setBrightness(0);                            // niente "neve" all'accensione
  bus.begin((int32_t)SPI_HZ, (int8_t)SPI_MODE3);
  pinMode(PIN_RST, OUTPUT);                    // reset hardware del pannello
  digitalWrite(PIN_RST, HIGH); delay(10);
  digitalWrite(PIN_RST, LOW);  delay(10);
  digitalWrite(PIN_RST, HIGH); delay(10);
  vendorInit();
  delay(20);
  lcd.setRotation(rotation);
  lcd.fillScreen(0x0000);
}

void setRotation(uint8_t rotation) { lcd.setRotation(rotation); }

void setBrightness(uint8_t percent) {
  if (percent > 100) percent = 100;
  analogWriteRange(255);
  uint16_t duty = 255 - (uint16_t)percent * 255 / 100;   // attivo basso
  if (percent == 0) digitalWrite(PIN_BACKLIGHT, HIGH);
  else analogWrite(PIN_BACKLIGHT, duty);
}

Arduino_GFX *gfx() { return &lcd; }
DisplaySink &sink() { return theSink; }

void DisplaySink::fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) {
  lcd.fillRect(x, y, w, h, c);
}

void DisplaySink::pushRgb(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) {
  lcd.draw16bitRGBBitmap(x, y, const_cast<uint16_t *>(px), w, h);
}

}  // namespace hw
