// =============================================================================
//  core/player.h — Il "regista": decide cosa mostrare e per quanto
// -----------------------------------------------------------------------------
//  Regole:
//   • si alternano sempre OROLOGIO e CONTENUTO, con durate casuali entro i range
//     del giorno o della notte (la notte l'orologio resta molto più a lungo);
//   • i contenuti normali alternano una SCENA e una SCRITTA, ciascuna pescata da
//     un mazzo mescolato: tutte escono una volta prima di ripetersi;
//   • un messaggio di Edo attivo esce un contenuto sì e uno no;
//   • nel giorno di una data speciale, il suo messaggio esce spesso;
//   • requestTakeover(): mostra subito il messaggio a tutto schermo per N secondi.
// =============================================================================
#pragma once
#include "hal.h"

namespace core {

enum class SlotKind : uint8_t { Clock, Scene, Scritta, Message, Special };

struct Slot {
  SlotKind kind = SlotKind::Clock;
  int16_t index = -1;        // indice del file per Scene/Scritta
  uint32_t startMs = 0;
  uint32_t durMs = 0;
};

struct Range { uint16_t minS, maxS; };

struct PlayerConfig {
  Range dayClock{15, 40}, dayContent{10, 30};
  Range nightClock{50, 90}, nightContent{8, 16};
};

struct PlayerInputs {
  bool night = false;
  bool msgActive = false;
  bool specialToday = false;
  uint16_t nScenes = 0, nScritte = 0;
};

class Player {
 public:
  static constexpr uint8_t MAX_ITEMS = 64;

  void begin(uint32_t seed, uint32_t nowMs);
  // Da chiamare spesso. Restituisce true quando inizia un nuovo slot (in out).
  bool tick(uint32_t nowMs, const PlayerInputs &in, Slot &out);
  void requestTakeover(uint32_t nowMs, uint32_t durMs);
  // Forza il passaggio allo slot successivo (comando "avanti" dalla pagina web).
  void skip() { forceNext_ = true; }
  // Da chiamare se cambia il numero di file (nuovi caricamenti).
  void resetBags() { sceneLeft_ = scrittaLeft_ = 0; }

  PlayerConfig cfg;
  const Slot &current() const { return cur_; }

 private:
  int16_t draw(uint8_t *bag, uint8_t &left, uint16_t n, int16_t &last);
  Slot nextSlot(uint32_t nowMs, const PlayerInputs &in);

  Rng rng_;
  Slot cur_;
  bool started_ = false, forceNext_ = false;
  bool takeover_ = false;
  uint32_t takeoverMs_ = 0;
  uint32_t contentCount_ = 0;
  bool nextIsScene_ = true;
  uint8_t sceneBag_[MAX_ITEMS], scrittaBag_[MAX_ITEMS];
  uint8_t sceneLeft_ = 0, scrittaLeft_ = 0;
  int16_t lastScene_ = -1, lastScritta_ = -1;
};

}  // namespace core
