// =============================================================================
//  Cubo olografico di Silvi — programma principale
// -----------------------------------------------------------------------------
//  Avvio:  display → immagine di avvio → Wi-Fi (o QR di configurazione) →
//          ora NTP → pagina web → ciclo.
//  Ciclo:  il Player (core/player.cpp) decide lo slot; qui si mostra, si
//          aggiornano meteo e messaggi e si gestiscono giorno e notte.
//
//  Memoria: le schermate disegnate dal codice ricevono un buffer allocato solo
//  mentre sono visibili; prima di una GIF tutto viene liberato (il decoder GIF
//  da solo occupa ~25 KB dei ~40 KB disponibili).
// =============================================================================
#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <LittleFS.h>
#include <WiFiManager.h>
#include <time.h>

#include "core/player.h"
#include "core/screens.h"
#include "display_hw.h"
#include "media.h"
#include "net_services.h"
#include "settings.h"
#include "web.h"

#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif

using namespace core;

namespace {

enum class Shown : uint8_t { None, Clock, Message, Media };
enum class TakeoverSrc : uint8_t { None, Message, Welcome };

Shown gShown = Shown::None;
uint8_t *gMem = nullptr;
ClockScreen gClock;
MessageScreen gMsgScreen;
Player gPlayer;

int8_t gWasNight = -1;               // -1 = non ancora valutato
TakeoverSrc gTakeover = TakeoverSrc::None;
bool gTakeoverRequested = false;
char gSpecialText[160] = "";
const char *kWelcomeFlag = "/sys/welcomed";

// -----------------------------------------------------------------------------
//  Tempo
// -----------------------------------------------------------------------------
uint32_t epochNow() {
  time_t t = time(nullptr);
  return t > 1700000000 ? (uint32_t)t : 0;
}

bool localNow(struct tm &out) {
  time_t t = time(nullptr);
  if (t < 1700000000) return false;
  localtime_r(&t, &out);
  return true;
}

bool isNight(const struct tm &t) {
  uint8_t s = gSettings.nightStart, e = gSettings.nightEnd, h = t.tm_hour;
  if (s == e) return false;
  return s > e ? (h >= s || h < e) : (h >= s && h < e);   // es. 20→7 attraversa la mezzanotte
}

// Domenica di Pasqua (calendario gregoriano, algoritmo di Meeus/Jones/Butcher).
void easterDate(int y, uint8_t &month, uint8_t &day) {
  int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4;
  int f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30;
  int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
  int m = (a + 11 * h + 22 * l) / 451;
  month = (h + l - 7 * m + 114) / 31;
  day = (h + l - 7 * m + 114) % 31 + 1;
}

// Messaggio della data speciale di oggi (Latin-1 maiuscolo), se esiste.
bool specialToday(const struct tm &t) {
  uint8_t em, ed;
  easterDate(t.tm_year + 1900, em, ed);
  for (uint8_t i = 0; i < gSettings.nDates; i++) {
    const SpecialDate &d = gSettings.dates[i];
    bool easter = d.month == SpecialDate::EASTER_MONTH;
    if ((easter && em == t.tm_mon + 1 && ed == t.tm_mday) ||
        (!easter && d.month == t.tm_mon + 1 && d.day == t.tm_mday)) {
      utf8ToLatin1(d.text, gSpecialText, sizeof(gSpecialText), true);
      return gSpecialText[0] != 0;
    }
  }
  gSpecialText[0] = 0;
  return false;
}

// -----------------------------------------------------------------------------
//  Schermate
// -----------------------------------------------------------------------------
void freeScreen() {
  media::gifStop();
  if (gMem) {
    free(gMem);
    gMem = nullptr;
  }
  gShown = Shown::None;
}

uint16_t gAllocFails = 0;   // schermate non disegnate per mancanza di RAM (vedi stato)

bool allocScreen(size_t bytes) {
  freeScreen();
  gMem = (uint8_t *)malloc(bytes);
  if (!gMem) {
    gAllocFails++;
    Serial.printf("[mem] impossibile allocare %u byte\n", bytes);
  }
  return gMem != nullptr;
}

void showClock() {
  if (!allocScreen(ClockScreen::BUF_BYTES)) return;
  gClock.begin(hw::sink(), gMem);
  gShown = Shown::Clock;
}

void showMessage(const char *latin1, const char *signature) {
  if (!allocScreen(MessageScreen::BUF_BYTES)) return;
  gMsgScreen.begin(hw::sink(), gMem, latin1, signature);
  gShown = Shown::Message;
}

void showMedia(const String &path) {
  freeScreen();
  if (path.length() && media::show(path)) gShown = Shown::Media;
  else showClock();   // file mancante o illeggibile: meglio l'orologio di uno schermo nero
}

void showStatus(const char *title, const char *line) {
  if (!allocScreen(MessageScreen::BUF_BYTES)) return;
  drawStatus(hw::sink(), gMem, title, line);
  freeScreen();
}

void startSlot(const Slot &s) {
  switch (s.kind) {
    case SlotKind::Clock:
      showClock();
      break;
    case SlotKind::Scene:
      showMedia(media::scenePath(s.index));
      break;
    case SlotKind::Scritta:
      showMedia(media::scrittaPath(s.index));
      break;
    case SlotKind::Message:
      if (gTakeover == TakeoverSrc::Welcome) {
        char t[160];
        utf8ToLatin1(gSettings.welcome, t, sizeof(t), true);
        showMessage(t, nullptr);
      } else {
        showMessage(messages::current().text, gSettings.signature);
        if (gTakeover == TakeoverSrc::Message) messages::markTakeoverDone();
      }
      gTakeover = TakeoverSrc::None;
      gTakeoverRequested = false;
      break;
    case SlotKind::Special:
      showMessage(gSpecialText, nullptr);
      break;
  }
}

void updateShown(uint32_t nowMs, bool timeValid, const struct tm &t) {
  switch (gShown) {
    case Shown::Clock: {
      ClockInfo ci;
      ci.timeValid = timeValid;
      if (timeValid) {
        ci.hh = t.tm_hour;
        ci.mm = t.tm_min;
        ci.wday = t.tm_wday;
        ci.mday = t.tm_mday;
        ci.mon = t.tm_mon;
      }
      const weather::Data &w = weather::data();
      ci.wxValid = w.valid;
      ci.temp = w.temp;
      ci.wmo = w.wmo;
      ci.isDay = w.isDay;
      ci.msgActive = messages::active(epochNow());
      gClock.update(hw::sink(), ci, nowMs);
      break;
    }
    case Shown::Message:
      gMsgScreen.update(hw::sink(), nowMs);
      break;
    case Shown::Media:
      media::gifUpdate(nowMs);
      break;
    default:
      break;
  }
}

// Toglie il messaggio attuale; se è sullo schermo, passa subito oltre.
void clearMessage() {
  messages::clear();
  if (gTakeover == TakeoverSrc::Message) {
    gTakeover = TakeoverSrc::None;
    gTakeoverRequested = false;
  }
  if (gShown == Shown::Message) gPlayer.skip();
}

void requestTakeover(TakeoverSrc src, uint32_t seconds) {
  if (seconds == 0) return;
  gTakeover = src;
  gTakeoverRequested = true;
  gPlayer.requestTakeover(millis(), seconds * 1000UL);
}

// -----------------------------------------------------------------------------
//  Rete
// -----------------------------------------------------------------------------
void connectWifi() {
  WiFiManager wm;
  wm.setHostname(gSettings.hostname);
  wm.setTitle("Cubo");
  wm.setConnectTimeout(20);
  wm.setConfigPortalTimeout(900);   // dopo 15 min senza configurazione riprova da capo
  wm.setAPCallback([](WiFiManager *) {
    // Il cubo non trova la rete: mostra saluto, istruzioni e QR dell'hotspot.
    hw::setBrightness(gSettings.brightnessDay);
    uint8_t *mem = (uint8_t *)malloc(SetupScreen::BUF_BYTES);
    if (mem) {
      SetupScreen().draw(hw::sink(), mem, gSettings.apName);
      free(mem);
    }
  });
  if (!wm.autoConnect(gSettings.apName)) {
    showStatus("RIPROVO", "Wi-Fi non configurato");
    delay(2000);
    ESP.restart();
  }
}

void wifiReset() {
  WiFiManager wm;
  wm.resetSettings();
  LittleFS.remove(kWelcomeFlag);   // a casa nuova torna anche il benvenuto
  delay(200);
  ESP.restart();
}

String statusJson() {
  struct tm t;
  bool tv = localNow(t);
  char now[24] = "non sincronizzata";
  if (tv) strftime(now, sizeof(now), "%d/%m %H:%M:%S", &t);
  const char *kinds[] = {"orologio", "scena", "scritta", "messaggio", "data speciale"};
  const weather::Data &w = weather::data();
  String s = "{";
  s += "\"version\":\"" FW_VERSION "\",";
  s += "\"ora\":\"" + String(now) + "\",";
  s += "\"notte\":\"" + String(gWasNight == 1 ? "si" : "no") + "\",";
  s += "\"slot\":\"" + String(kinds[(int)gPlayer.current().kind]) + "\",";
  s += "\"meteo\":\"" + (w.valid ? String(w.temp) + " C, codice " + String(w.wmo) : weather::lastError()) + "\",";
  String mt = messages::current().text;
  mt.replace("\"", "'");
  s += "\"messaggio\":\"" + (messages::active(epochNow()) ? mt : String("nessuno")) + "\",";
  s += "\"ntfy\":\"" + String(gSettings.ntfyTopic[0] ? (messages::lastError().length() ? messages::lastError() : String("ok")) : String("spento")) + "\",";
  s += "\"file\":\"" + String(media::sceneCount()) + " scene, " + String(media::scrittaCount()) + " scritte\",";
  s += "\"wifi\":\"" + WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm) " + WiFi.localIP().toString() + "\",";
  s += "\"memoria\":\"" + String(ESP.getFreeHeap()) + " B liberi, blocco max " + String(ESP.getMaxFreeBlockSize()) + " B\",";
  s += "\"errori memoria\":\"" + String(gAllocFails) + "\",";
  s += "\"acceso da\":\"" + String(millis() / 60000) + " min\"";
  return s + "}";
}

void applyCycleSettings() { gPlayer.cfg = gSettings.cycle; }

}  // namespace

// =============================================================================
void setup() {
  Serial.begin(115200);
  Serial.println(F("\n[cubo] avvio firmware " FW_VERSION));

  if (!LittleFS.begin()) {
    LittleFS.format();
    LittleFS.begin();
  }
  LittleFS.mkdir("/sys");
  LittleFS.mkdir("/scene");
  LittleFS.mkdir("/scritte");
  LittleFS.mkdir("/sys/boot");
  settings::load();

  hw::displayBegin(gSettings.rotation);
  if (!media::showBootImage()) showStatus("SILVI SILVI", "");
  hw::setBrightness(gSettings.brightnessDay);

  connectWifi();
  media::gifStop();

  configTime(gSettings.tz, "pool.ntp.org", "time.google.com");
  MDNS.begin(gSettings.hostname);

  ArduinoOTA.setHostname(gSettings.hostname);
  ArduinoOTA.setPassword(gSettings.otaPassword);
  ArduinoOTA.onStart([] {
    freeScreen();
    showStatus("AGGIORNAMENTO", "non staccare la corrente");
  });
  ArduinoOTA.begin();

  web::Hooks hooks;
  hooks.onFilesChanged = [] {
    media::scan();
    gPlayer.resetBags();
  };
  hooks.onSettingsChanged = [] {
    hw::setRotation(gSettings.rotation);
    applyCycleSettings();
    gWasNight = -1;   // riapplica la luminosità
    gPlayer.skip();
  };
  hooks.onSkip = [] { gPlayer.skip(); };
  hooks.onClearMessage = clearMessage;
  hooks.onTestMessage = [](const String &txt) {
    if (!txt.length()) return;
    if (txt.startsWith("/cancella")) {   // stesso comando di ntfy
      clearMessage();
      return;
    }
    messages::inject(txt.c_str(), epochNow());
    requestTakeover(TakeoverSrc::Message, 30);   // prova: 30 secondi a tutto schermo
  };
  hooks.onWifiReset = wifiReset;
  hooks.statusJson = statusJson;
  web::begin(hooks);

  media::scan();
  messages::begin();
  applyCycleSettings();
  gPlayer.begin(ESP.random(), millis());

  // Benvenuto: una sola volta (il flag si azzera con "Reset Wi-Fi").
  if (gSettings.welcome[0] && !LittleFS.exists(kWelcomeFlag)) {
    File f = LittleFS.open(kWelcomeFlag, "w");
    if (f) f.close();
    requestTakeover(TakeoverSrc::Welcome, 120);
  }
  Serial.printf("[cubo] pronto: http://%s.local  (%s)\n", gSettings.hostname,
                WiFi.localIP().toString().c_str());
}

void loop() {
  web::loop();
  ArduinoOTA.handle();
  MDNS.update();

  const uint32_t nowMs = millis();
  struct tm t;
  const bool timeValid = localNow(t);
  const bool night = timeValid && isNight(t);
  const uint32_t epoch = epochNow();

  // Giorno / notte: luminosità
  if ((int8_t)night != gWasNight) {
    gWasNight = night;
    hw::setBrightness(night ? gSettings.brightnessNight : gSettings.brightnessDay);
  }

  // Rete solo quando lo schermo è "fermo": orologio o foto statica.
  bool quiet = gShown == Shown::Clock || (gShown == Shown::Media && !media::gifPlaying());
  if (quiet) {
    weather::maybeRefresh(nowMs);
    messages::maybePoll(nowMs, epoch);
  }

  // Messaggio nuovo (o arrivato di notte): tutto schermo appena è giorno.
  const messages::Message &m = messages::current();
  bool msgActive = messages::active(epoch);
  if (msgActive && !m.takeoverDone && !night && !gTakeoverRequested) {
    requestTakeover(TakeoverSrc::Message, gSettings.takeoverSeconds);
    if (gSettings.takeoverSeconds == 0) messages::markTakeoverDone();
  }

  PlayerInputs in;
  in.night = night;
  in.msgActive = msgActive;
  in.specialToday = timeValid && specialToday(t);
  in.nScenes = media::sceneCount();
  in.nScritte = media::scrittaCount();

  Slot s;
  if (gPlayer.tick(nowMs, in, s)) startSlot(s);
  updateShown(nowMs, timeValid, t);
  yield();
}
