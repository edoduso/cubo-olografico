// =============================================================================
//  Firmware PONTE — serve solo a passare dal firmware originale GeekMagic al
//  firmware del Cubo di Silvi.
// -----------------------------------------------------------------------------
//  Perché serve: l'aggiornamento via Wi-Fi scrive il nuovo firmware nello
//  spazio libero accanto a quello in uso. Il firmware originale (~505 KB) lascia
//  ~500 KB liberi, troppo pochi per il nostro (~690 KB) → "Error 4: not enough
//  space". Questo ponte è piccolo (entra nei 500 KB) e usa la mappa di memoria
//  del firmware definitivo (1 MB programma + 2 MB file): una volta avviato,
//  lascia quasi 2 MB per l'aggiornamento, e il firmware completo ci sta.
//
//  Cosa fa:
//    1. prova a collegarsi al Wi-Fi salvato dal firmware originale;
//    2. se non ci riesce in 20 s, crea l'hotspot aperto "Cubo-ponte"
//       (indirizzo 192.168.4.1);
//    3. mostra sul cubo l'indirizzo da aprire e offre la pagina /update
//       (utente admin, password cubo), con la barra di avanzamento sul display.
//  Non tocca i file: il firmware definitivo preparerà da solo il suo spazio.
// =============================================================================
#include <ESP8266HTTPUpdateServer.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>

#include "display_hw.h"

namespace {

constexpr uint8_t ROTATION = 4;              // come il firmware definitivo (specchiata per il prisma)
constexpr uint32_t WIFI_TIMEOUT_MS = 20000;
const char *AP_NAME = "Cubo-ponte";
const char *HOSTNAME = "cubo-ponte";         // → http://cubo-ponte.local/update
const char *UPDATE_USER = "admin";
const char *UPDATE_PASS = "cubo";

ESP8266WebServer server(80);
ESP8266HTTPUpdateServer updater;

// Tre righe centrate, testo bianco su nero (font di sistema 6×8 ingrandito).
void screen(const char *title, const char *line1, const char *line2) {
  Arduino_GFX *g = hw::gfx();
  g->fillScreen(0x0000);
  auto centered = [&](const char *s, int16_t y, uint8_t size, uint16_t color) {
    g->setTextSize(size);
    g->setTextColor(color);
    int16_t w = strlen(s) * 6 * size;
    g->setCursor((240 - w) / 2, y);
    g->print(s);
  };
  centered(title, 60, 3, 0xFEAD);    // stesso colore accento del firmware definitivo
  centered(line1, 120, 2, 0xFFFF);
  centered(line2, 150, 2, 0x9CD3);
}

void progressBar(size_t done, size_t total) {
  static uint8_t lastPct = 255;
  uint8_t pct = total ? done * 100 / total : 0;
  if (pct == lastPct) return;
  if (lastPct == 255) screen("CARICO...", "non spegnere", "il cubo");
  lastPct = pct;
  Arduino_GFX *g = hw::gfx();
  g->drawRect(20, 190, 200, 16, 0xFFFF);
  g->fillRect(22, 192, 196 * pct / 100, 12, 0xFEAD);
}

}  // namespace

void setup() {
  Serial.begin(115200);
  hw::displayBegin(ROTATION);
  hw::setBrightness(70);
  screen("PONTE", "mi collego", "al Wi-Fi...");

  // WiFi.begin() senza argomenti usa la rete salvata nella flash dal firmware originale.
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname(HOSTNAME);
  WiFi.begin();
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_TIMEOUT_MS) delay(200);

  String ip;
  if (WiFi.status() == WL_CONNECTED) {
    ip = WiFi.localIP().toString();
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP(AP_NAME);
    ip = WiFi.softAPIP().toString();   // 192.168.4.1
  }
  MDNS.begin(HOSTNAME);

  updater.setup(&server, "/update", UPDATE_USER, UPDATE_PASS);
  server.on("/", [] {
    server.sendHeader("Location", "/update");
    server.send(302);
  });
  Update.onProgress(progressBar);
  server.begin();

  String addr = ip + "/update";
  if (WiFi.getMode() == WIFI_AP) screen("PONTE", "rete Cubo-ponte", addr.c_str());
  else screen("PONTE PRONTO", "apri nel browser", addr.c_str());
}

void loop() {
  server.handleClient();
  MDNS.update();
}
