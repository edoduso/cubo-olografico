// =============================================================================
//  simulator/sim_main.cpp — Ponte WebAssembly verso il codice del firmware
// -----------------------------------------------------------------------------
//  Compila firmware/src/core/* (gli stessi file del cubo) e li espone al
//  browser. Scene e scritte sono file JPG/GIF: quelle le disegna il browser;
//  orologio, meteo animato, messaggi e QR li disegna questo codice in un
//  framebuffer 240×240 RGB565 identico a quello inviato al display del cubo.
//
//  Build: vedi simulator/build.sh
// =============================================================================
#include "core/player.h"
#include "core/screens.h"

using namespace core;

#define EXPORT extern "C" __attribute__((visibility("default")))

namespace {

struct FrameSink : Sink {
  uint16_t fb[SCREEN * SCREEN];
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
};

FrameSink gSink;
uint8_t gMem[16384];
char gIn[512];          // buffer di scambio testi (UTF-8 scritto da JavaScript)
char gMessage[200] = "";
char gSpecial[200] = "";
char gSignature[32] = "Edo";

ClockScreen gClock;
MessageScreen gMsg;
Player gPlayer;
Slot gSlot;
ClockInfo gInfo;
enum Shown { NONE, CLOCK, MESSAGE, MEDIA } gShown = NONE;

}  // namespace

EXPORT uint16_t *sim_fb() { return gSink.fb; }
EXPORT char *sim_inbuf() { return gIn; }

EXPORT void sim_init(uint32_t seed, uint32_t nowMs) { gPlayer.begin(seed, nowMs); }

EXPORT void sim_config(uint16_t dc0, uint16_t dc1, uint16_t dx0, uint16_t dx1, uint16_t nc0,
                       uint16_t nc1, uint16_t nx0, uint16_t nx1) {
  gPlayer.cfg.dayClock = {dc0, dc1};
  gPlayer.cfg.dayContent = {dx0, dx1};
  gPlayer.cfg.nightClock = {nc0, nc1};
  gPlayer.cfg.nightContent = {nx0, nx1};
}

// Testi: JavaScript scrive l'UTF-8 in sim_inbuf() e poi chiama una di queste.
EXPORT void sim_set_message() { utf8ToLatin1(gIn, gMessage, sizeof(gMessage), true); }
EXPORT void sim_set_special() { utf8ToLatin1(gIn, gSpecial, sizeof(gSpecial), true); }
EXPORT void sim_set_signature() { utf8ToLatin1(gIn, gSignature, sizeof(gSignature), false); }

EXPORT void sim_set_clock(int valid, int hh, int mm, int wday, int mday, int mon) {
  gInfo.timeValid = valid;
  gInfo.hh = hh; gInfo.mm = mm; gInfo.wday = wday; gInfo.mday = mday; gInfo.mon = mon;
}
EXPORT void sim_set_weather(int valid, int temp, int wmo, int isDay) {
  gInfo.wxValid = valid; gInfo.temp = temp; gInfo.wmo = wmo; gInfo.isDay = isDay;
}

EXPORT void sim_takeover(uint32_t nowMs, uint32_t durMs) { gPlayer.requestTakeover(nowMs, durMs); }
EXPORT void sim_skip() { gPlayer.skip(); }

// Ritorna: 0 = niente di nuovo, 1 = nuovo slot iniziato.
EXPORT int sim_tick(uint32_t nowMs, int night, int msgActive, int special, int nScenes, int nScritte) {
  PlayerInputs in;
  in.night = night; in.msgActive = msgActive; in.specialToday = special && gSpecial[0];
  in.nScenes = nScenes; in.nScritte = nScritte;
  gInfo.msgActive = msgActive;
  Slot s;
  int started = 0;
  if (gPlayer.tick(nowMs, in, s)) {
    gSlot = s;
    started = 1;
    switch (s.kind) {
      case SlotKind::Clock:
        gClock.begin(gSink, gMem);
        gShown = CLOCK;
        break;
      case SlotKind::Message:
        gMsg.begin(gSink, gMem, gMessage, gSignature);
        gShown = MESSAGE;
        break;
      case SlotKind::Special:
        gMsg.begin(gSink, gMem, gSpecial, nullptr);
        gShown = MESSAGE;
        break;
      default:
        gShown = MEDIA;   // la disegna il browser
        break;
    }
  }
  if (gShown == CLOCK) gClock.update(gSink, gInfo, nowMs);
  else if (gShown == MESSAGE) gMsg.update(gSink, nowMs);
  return started;
}

EXPORT int sim_slot_kind() { return (int)gSlot.kind; }
EXPORT int sim_slot_index() { return gSlot.index; }
EXPORT uint32_t sim_slot_start() { return gSlot.startMs; }
EXPORT uint32_t sim_slot_dur() { return gSlot.durMs; }

// Schermata di configurazione Wi-Fi (nome dell'hotspot in sim_inbuf()).
EXPORT void sim_show_setup() {
  SetupScreen().draw(gSink, gMem, gIn);
  gShown = NONE;
}
