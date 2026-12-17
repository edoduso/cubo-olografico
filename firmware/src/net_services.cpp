// =============================================================================
//  net_services.cpp — Implementazione meteo e messaggi
// =============================================================================
#include "net_services.h"

#include <ArduinoJson.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <LittleFS.h>

#include "core/gfx.h"
#include "settings.h"

// =============================================================================
//  Meteo — https://open-meteo.com (gratuito, senza chiave né account)
// =============================================================================
namespace weather {

namespace {
Data gData;
String gError = "in attesa";
uint32_t gNextMs = 0;
constexpr uint32_t OK_INTERVAL = 15UL * 60 * 1000;    // ogni 15 minuti
constexpr uint32_t RETRY_INTERVAL = 2UL * 60 * 1000;  // dopo un errore, 2 minuti
}  // namespace

const Data &data() { return gData; }
String lastError() { return gError; }

bool maybeRefresh(uint32_t nowMs) {
  if (WiFi.status() != WL_CONNECTED) return false;
  if (gNextMs && (int32_t)(nowMs - gNextMs) < 0) return false;

  String url = "http://api.open-meteo.com/v1/forecast?latitude=" + String(gSettings.lat, 4) +
               "&longitude=" + String(gSettings.lon, 4) +
               "&current=temperature_2m,weather_code,is_day&timezone=auto";
  WiFiClient client;
  HTTPClient http;
  http.setTimeout(6000);
  http.useHTTP10(true);   // niente chunked: si può leggere a flusso
  bool ok = false;
  if (http.begin(client, url)) {
    int code = http.GET();
    if (code == HTTP_CODE_OK) {
      JsonDocument filter;
      filter["current"]["temperature_2m"] = true;
      filter["current"]["weather_code"] = true;
      filter["current"]["is_day"] = true;
      JsonDocument doc;
      if (!deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter))) {
        JsonObjectConst c = doc["current"];
        if (!c.isNull()) {
          float t = c["temperature_2m"] | 0.0f;
          gData.temp = (int8_t)(t < 0 ? t - 0.5f : t + 0.5f);
          gData.wmo = c["weather_code"] | 0;
          gData.isDay = (c["is_day"] | 1) == 1;
          gData.valid = true;
          gData.fetchedMs = nowMs;
          ok = true;
          gError = "";
        }
      } else {
        gError = "risposta non valida";
      }
    } else {
      gError = "HTTP " + String(code);
    }
    http.end();
  }
  gNextMs = nowMs + (ok ? OK_INTERVAL : RETRY_INTERVAL);
  return true;
}

}  // namespace weather

// =============================================================================
//  Messaggi — https://ntfy.sh (Edo scrive dall'app ntfy sul telefono)
// =============================================================================
namespace messages {

namespace {
Message gMsg;
char gLastId[24] = "";
uint32_t gNextPollMs = 0;
String gError = "";
constexpr const char *kPath = "/sys/msg.json";
constexpr uint32_t POLL_INTERVAL = 60UL * 1000;

void save() {
  JsonDocument d;
  d["id"] = gMsg.id;
  d["text"] = gMsg.text;
  d["received"] = gMsg.receivedEpoch;
  d["takeover_done"] = gMsg.takeoverDone;
  d["last_id"] = gLastId;
  File f = LittleFS.open(kPath, "w");
  if (!f) return;
  serializeJson(d, f);
  f.close();
}

void setText(const char *utf8) {
  core::utf8ToLatin1(utf8, gMsg.text, sizeof(gMsg.text), true);
}
}  // namespace

void begin() {
  File f = LittleFS.open(kPath, "r");
  if (!f) return;
  JsonDocument d;
  if (!deserializeJson(d, f)) {
    strlcpy(gMsg.id, d["id"] | "", sizeof(gMsg.id));
    strlcpy(gMsg.text, d["text"] | "", sizeof(gMsg.text));
    gMsg.receivedEpoch = d["received"] | 0;
    gMsg.takeoverDone = d["takeover_done"] | true;
    strlcpy(gLastId, d["last_id"] | "", sizeof(gLastId));
  }
  f.close();
}

const Message &current() { return gMsg; }
String lastError() { return gError; }

bool active(uint32_t epochNow) {
  if (!gMsg.text[0]) return false;
  if (epochNow < 1700000000UL) return true;   // ora non ancora sincronizzata: lo si tiene
  return epochNow - gMsg.receivedEpoch < (uint32_t)gSettings.messageHours * 3600UL;
}

void markTakeoverDone() {
  gMsg.takeoverDone = true;
  save();
}

void clear() {
  gMsg = Message();
  save();
}

void inject(const char *utf8, uint32_t epochNow) {
  strlcpy(gMsg.id, "locale", sizeof(gMsg.id));
  setText(utf8);
  gMsg.receivedEpoch = epochNow;
  gMsg.takeoverDone = false;
  save();
}

bool maybePoll(uint32_t nowMs, uint32_t epochNow) {
  if (!gSettings.ntfyTopic[0] || WiFi.status() != WL_CONNECTED) return false;
  if (gNextPollMs && (int32_t)(nowMs - gNextPollMs) < 0) return false;
  gNextPollMs = nowMs + POLL_INTERVAL;

  // since=<ultimo id> evita di rileggere messaggi già visti; al primo avvio
  // si recuperano quelli delle ultime ore di validità.
  String url = String(gSettings.ntfyServer) + "/" + gSettings.ntfyTopic + "/json?poll=1&since=";
  url += gLastId[0] ? String(gLastId) : String(gSettings.messageHours) + "h";

  WiFiClient client;
  HTTPClient http;
  http.setTimeout(6000);
  http.useHTTP10(true);
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != HTTP_CODE_OK) {
    gError = "HTTP " + String(code);
    http.end();
    return false;
  }
  gError = "";
  bool gotNew = false;
  // Risposta: un oggetto JSON per riga (NDJSON), dal più vecchio al più recente.
  Stream &s = http.getStream();
  JsonDocument filter;
  filter["id"] = true;
  filter["event"] = true;
  filter["message"] = true;
  filter["time"] = true;
  while (true) {
    JsonDocument d;
    DeserializationError e = deserializeJson(d, s, DeserializationOption::Filter(filter));
    if (e) break;   // fine del flusso
    const char *ev = d["event"] | "";
    if (strcmp(ev, "message") != 0) continue;
    strlcpy(gLastId, d["id"] | "", sizeof(gLastId));
    const char *txt = d["message"] | "";
    if (strncmp(txt, "/cancella", 9) == 0) {   // comando: rimuove il messaggio attuale
      gMsg = Message();
      gotNew = false;
      continue;
    }
    strlcpy(gMsg.id, gLastId, sizeof(gMsg.id));
    setText(txt);
    uint32_t t = d["time"] | 0;
    gMsg.receivedEpoch = t ? t : epochNow;
    gMsg.takeoverDone = false;
    gotNew = true;
  }
  http.end();
  save();
  return gotNew;
}

}  // namespace messages
