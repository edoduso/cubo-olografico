// =============================================================================
//  web.h — Pagina di gestione essenziale (http://cubo.local) e aggiornamenti
// =============================================================================
#pragma once
#include <Arduino.h>
#include <functional>

namespace web {

// Azioni che la pagina può chiedere al programma principale.
struct Hooks {
  std::function<void()> onFilesChanged;              // upload / cancellazione
  std::function<void()> onSettingsChanged;           // config salvata
  std::function<void()> onSkip;                      // "avanti"
  std::function<void(const String &)> onTestMessage;   // prova messaggio
  std::function<void()> onClearMessage;                 // "Cancella messaggio"
  std::function<void()> onWifiReset;
  std::function<String()> statusJson;
};

void begin(const Hooks &hooks);
void loop();

}  // namespace web
