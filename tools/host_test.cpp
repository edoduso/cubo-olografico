// =============================================================================
//  tools/host_test.cpp — Test del codice condiviso sul PC (senza il cubo)
// -----------------------------------------------------------------------------
//  1. Disegna le schermate in un framebuffer e le salva come immagini PPM.
//  2. Simula 24 ore di ciclo e misura quanto tempo resta a schermo l'orologio.
//
//  Compilazione (dalla radice del repository):
//    g++ -std=c++17 -O2 -Ifirmware/src -o /tmp/host_test tools/host_test.cpp
//        firmware/src/core/*.cpp firmware/src/core/qrcode.c && /tmp/host_test out/
// =============================================================================
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/player.h"
#include "core/screens.h"

using namespace core;

struct FrameSink : Sink {
  uint16_t fb[SCREEN * SCREEN] = {0};
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    for (int j = y; j < y + h; j++)
      for (int i = x; i < x + w; i++)
        if (i >= 0 && i < SCREEN && j >= 0 && j < SCREEN) fb[j * SCREEN + i] = c;
  }
  void pushRgb(int16_t x, int16_t y, int16_t w, int16_t h, const uint16_t *px) override {
    for (int j = 0; j < h; j++)
      for (int i = 0; i < w; i++) {
        int X = x + i, Y = y + j;
        if (X >= 0 && X < SCREEN && Y >= 0 && Y < SCREEN) fb[Y * SCREEN + X] = px[j * w + i];
      }
  }
  void save(const std::string &path) {
    FILE *f = fopen(path.c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", SCREEN, SCREEN);
    for (int i = 0; i < SCREEN * SCREEN; i++) {
      uint16_t c = fb[i];
      unsigned char rgb[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31),
                              (unsigned char)(((c >> 5) & 63) * 255 / 63),
                              (unsigned char)((c & 31) * 255 / 31)};
      fwrite(rgb, 1, 3, f);
    }
    fclose(f);
  }
};

static uint8_t mem[16384];

int main(int argc, char **argv) {
  std::string dir = argc > 1 ? argv[1] : "./";
  FrameSink sink;

  // --- Orologio in varie condizioni meteo ------------------------------------
  struct Case { const char *name; uint8_t wmo; int8_t temp; bool day; bool msg; uint32_t t; };
  Case cases[] = {
      {"clock_sereno", 0, 7, true, false, 0},       {"clock_notte", 0, -2, false, false, 0},
      {"clock_poco_nuv", 2, 12, true, false, 0},    {"clock_pioggia", 63, 9, true, false, 0},
      {"clock_neve", 73, -1, true, false, 0},       {"clock_temporale", 95, 18, true, false, 0},
      {"clock_nebbia", 45, 4, true, false, 0},      {"clock_messaggio", 3, 11, true, true, 5000},
  };
  for (auto &c : cases) {
    ClockScreen cs;
    cs.begin(sink, mem);
    ClockInfo ci;
    ci.timeValid = true; ci.hh = 21; ci.mm = 47; ci.wday = 3; ci.mday = 17; ci.mon = 11;
    ci.wxValid = true; ci.wmo = c.wmo; ci.temp = c.temp; ci.isDay = c.day; ci.msgActive = c.msg;
    cs.update(sink, ci, 1000 + c.t);
    sink.save(dir + c.name + ".ppm");
  }
  {
    ClockScreen cs;
    cs.begin(sink, mem);
    ClockInfo ci;
    cs.update(sink, ci, 1000);
    sink.save(dir + "clock_avvio.ppm");
  }

  // --- Messaggi ----------------------------------------------------------------
  // Le date speciali scelte per Silvi (\x7F = cuore), più un messaggio firmato.
  const char *msgs[][2] = {{"AUGURI \x7F", ""},
                           {"MI HAI FATTO UN REGALO?", ""},
                           {"BUON NATALE", ""},
                           {"BUONA PASQUA", ""},
                           {"OGGI ERAVAMO ALLE 3 CIME :)", ""},
                           {"OGGI ERAVAMO AL VITTORIALE :)", ""},
                           {"BUSTINA STASERA?", "Edo"}};
  const int nMsgs = sizeof(msgs) / sizeof(msgs[0]);
  for (int i = 0; i < nMsgs; i++) {
    MessageScreen ms;
    ms.begin(sink, mem, msgs[i][0], msgs[i][1]);
    ms.update(sink, 0);
    sink.save(dir + "msg_" + std::to_string(i) + ".ppm");
  }

  // --- Configurazione Wi-Fi ----------------------------------------------------
  SetupScreen ss;
  ss.draw(sink, mem, "Cubo-di-Silvi");
  sink.save(dir + "setup.ppm");
  drawStatus(sink, mem, "AGGIORNAMENTO", "non staccare la corrente");
  sink.save(dir + "status.ppm");

  // --- Simulazione 24 h del ciclo ---------------------------------------------------
  for (int night = 0; night < 2; night++) {
    Player p;
    p.begin(42, 0);
    PlayerInputs in;
    in.night = night;
    in.nScenes = 15;
    in.nScritte = 15;
    uint64_t clockMs = 0, total = 24ull * 3600 * 1000;
    int scenes = 0, scritte = 0, maxClock = 0, minClock = 1e9;
    Slot s;
    for (uint32_t t = 0; t < total; t += 250) {
      if (p.tick(t, in, s)) {
        if (s.kind == SlotKind::Scene) scenes++;
        if (s.kind == SlotKind::Scritta) scritte++;
        if (s.kind == SlotKind::Clock) {
          if ((int)s.durMs > maxClock) maxClock = s.durMs;
          if ((int)s.durMs < minClock) minClock = s.durMs;
        }
      }
      if (p.current().kind == SlotKind::Clock) clockMs += 250;
    }
    printf("%s: orologio %.1f%% del tempo (slot %d-%d s), scene %d, scritte %d\n",
           night ? "NOTTE" : "GIORNO", 100.0 * clockMs / total, minClock / 1000, maxClock / 1000, scenes,
           scritte);
  }
  return 0;
}
