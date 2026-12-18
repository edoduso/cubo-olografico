// =============================================================================
//  settings.cpp — Lettura/scrittura di /sys/config.json
// =============================================================================
#include "settings.h"

#include <ArduinoJson.h>
#include <LittleFS.h>

Settings gSettings;

namespace {

constexpr const char *kPath = "/sys/config.json";

template <typename T>
T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

void copyStr(char *dst, size_t cap, const char *src) {
  if (!src) return;
  strncpy(dst, src, cap - 1);
  dst[cap - 1] = 0;
}

void readRange(JsonVariantConst v, core::Range &r) {
  if (!v.is<JsonArrayConst>()) return;
  uint16_t a = v[0] | r.minS, b = v[1] | r.maxS;
  a = clampv<uint16_t>(a, 3, 3600);
  b = clampv<uint16_t>(b, a, 3600);
  r = {a, b};
}

void writeRange(JsonObject o, const char *key, const core::Range &r) {
  JsonArray a = o[key].to<JsonArray>();
  a.add(r.minS);
  a.add(r.maxS);
}

}  // namespace

namespace settings {

String toJson() {
  const Settings &s = gSettings;
  JsonDocument d;
  d["ap_name"] = s.apName;
  d["hostname"] = s.hostname;
  d["ota_password"] = s.otaPassword;
  d["signature"] = s.signature;
  d["welcome"] = s.welcome;
  d["lat"] = s.lat;
  d["lon"] = s.lon;
  d["tz"] = s.tz;
  d["rotation"] = s.rotation;
  d["brightness_day"] = s.brightnessDay;
  d["brightness_night"] = s.brightnessNight;
  d["night_start"] = s.nightStart;
  d["night_end"] = s.nightEnd;
  JsonObject c = d["cycle"].to<JsonObject>();
  writeRange(c, "day_clock", s.cycle.dayClock);
  writeRange(c, "day_content", s.cycle.dayContent);
  writeRange(c, "night_clock", s.cycle.nightClock);
  writeRange(c, "night_content", s.cycle.nightContent);
  JsonObject m = d["messages"].to<JsonObject>();
  m["server"] = s.ntfyServer;
  m["topic"] = s.ntfyTopic;
  m["hours"] = s.messageHours;
  m["takeover_seconds"] = s.takeoverSeconds;
  JsonArray dates = d["special_dates"].to<JsonArray>();
  for (uint8_t i = 0; i < s.nDates; i++) {
    JsonObject o = dates.add<JsonObject>();
    char md[6];
    if (s.dates[i].month == SpecialDate::EASTER_MONTH) snprintf(md, sizeof(md), "pasqua");
    else snprintf(md, sizeof(md), "%02u-%02u", s.dates[i].month, s.dates[i].day);
    o["date"] = md;   // formato MM-GG
    o["text"] = s.dates[i].text;
  }
  String out;
  serializeJsonPretty(d, out);
  return out;
}

bool fromJson(const String &json, String &error) {
  JsonDocument d;
  DeserializationError e = deserializeJson(d, json);
  if (e) {
    error = String("JSON non valido: ") + e.c_str();
    return false;
  }
  Settings &s = gSettings;
  copyStr(s.apName, sizeof(s.apName), d["ap_name"] | s.apName);
  copyStr(s.hostname, sizeof(s.hostname), d["hostname"] | s.hostname);
  copyStr(s.otaPassword, sizeof(s.otaPassword), d["ota_password"] | s.otaPassword);
  copyStr(s.signature, sizeof(s.signature), d["signature"] | s.signature);
  copyStr(s.welcome, sizeof(s.welcome), d["welcome"] | s.welcome);
  s.lat = clampv<float>(d["lat"] | s.lat, -90, 90);
  s.lon = clampv<float>(d["lon"] | s.lon, -180, 180);
  copyStr(s.tz, sizeof(s.tz), d["tz"] | s.tz);
  s.rotation = clampv<uint8_t>(d["rotation"] | s.rotation, 0, 7);
  s.brightnessDay = clampv<uint8_t>(d["brightness_day"] | s.brightnessDay, 1, 100);
  s.brightnessNight = clampv<uint8_t>(d["brightness_night"] | s.brightnessNight, 0, 100);
  s.nightStart = clampv<uint8_t>(d["night_start"] | s.nightStart, 0, 23);
  s.nightEnd = clampv<uint8_t>(d["night_end"] | s.nightEnd, 0, 23);
  JsonVariantConst c = d["cycle"];
  readRange(c["day_clock"], s.cycle.dayClock);
  readRange(c["day_content"], s.cycle.dayContent);
  readRange(c["night_clock"], s.cycle.nightClock);
  readRange(c["night_content"], s.cycle.nightContent);
  JsonVariantConst m = d["messages"];
  copyStr(s.ntfyServer, sizeof(s.ntfyServer), m["server"] | s.ntfyServer);
  copyStr(s.ntfyTopic, sizeof(s.ntfyTopic), m["topic"] | s.ntfyTopic);
  s.messageHours = clampv<uint16_t>(m["hours"] | s.messageHours, 1, 720);
  s.takeoverSeconds = clampv<uint16_t>(m["takeover_seconds"] | s.takeoverSeconds, 0, 3600);
  JsonArrayConst dates = d["special_dates"];
  if (!dates.isNull()) {
    s.nDates = 0;
    for (JsonObjectConst o : dates) {
      if (s.nDates >= Settings::MAX_DATES) break;
      const char *md = o["date"] | "";
      unsigned mo = 0, dy = 0;
      if (strcasecmp(md, "pasqua") == 0) {
        mo = SpecialDate::EASTER_MONTH;
        dy = 1;
      } else if (sscanf(md, "%u-%u", &mo, &dy) != 2 || mo < 1 || mo > 12 || dy < 1 || dy > 31) {
        continue;
      }
      SpecialDate &sd = s.dates[s.nDates++];
      sd.month = mo;
      sd.day = dy;
      copyStr(sd.text, sizeof(sd.text), o["text"] | "");
    }
  }
  return true;
}

bool load() {
  File f = LittleFS.open(kPath, "r");
  if (!f) return save();   // primo avvio: scrive i valori predefiniti
  String json = f.readString();
  f.close();
  String err;
  if (!fromJson(json, err)) {
    Serial.printf("[config] %s\n", err.c_str());
    return false;
  }
  return true;
}

bool save() {
  LittleFS.mkdir("/sys");
  File f = LittleFS.open(kPath, "w");
  if (!f) return false;
  f.print(toJson());
  f.close();
  return true;
}

}  // namespace settings
