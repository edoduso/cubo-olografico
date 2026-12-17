// =============================================================================
//  net_services.h — Meteo (Open-Meteo) e messaggi a distanza (ntfy)
// -----------------------------------------------------------------------------
//  Entrambi usano HTTP semplice (niente TLS: sull'ESP8266 costerebbe ~20 KB di
//  RAM, che servono alle GIF). Le chiamate sono brevi e bloccanti, quindi
//  main.cpp le esegue solo mentre è a schermo l'orologio o una foto statica.
// =============================================================================
#pragma once
#include <Arduino.h>

namespace weather {
struct Data {
  bool valid = false;
  int8_t temp = 0;
  uint8_t wmo = 0;
  bool isDay = true;
  uint32_t fetchedMs = 0;
};
const Data &data();
// true se ha fatto una richiesta (riuscita o no)
bool maybeRefresh(uint32_t nowMs);
String lastError();
}  // namespace weather

namespace messages {
struct Message {
  char id[24] = "";
  char text[200] = "";       // Latin-1 maiuscolo, pronto per lo schermo
  uint32_t receivedEpoch = 0;
  bool takeoverDone = false; // già mostrato a tutto schermo
};

void begin();                       // carica /sys/msg.json
const Message &current();
bool active(uint32_t epochNow);     // esiste ed è nelle ore di validità
// Interroga ntfy (al massimo una volta al minuto). Restituisce true se è arrivato
// un messaggio NUOVO da mostrare.
bool maybePoll(uint32_t nowMs, uint32_t epochNow);
void markTakeoverDone();
void clear();
// Inserisce un messaggio come se fosse arrivato da ntfy (test dalla pagina web).
void inject(const char *utf8, uint32_t epochNow);
String lastError();
}  // namespace messages
