// =============================================================================
//  core/player.cpp — Implementazione del ciclo
// =============================================================================
#include "player.h"

namespace core {

void Player::begin(uint32_t seed, uint32_t nowMs) {
  rng_ = Rng(seed);
  started_ = false;
  takeover_ = false;
  sceneLeft_ = scrittaLeft_ = 0;
  contentCount_ = 0;
  cur_ = Slot{SlotKind::Clock, -1, nowMs, 0};
}

void Player::requestTakeover(uint32_t, uint32_t durMs) {
  takeover_ = true;
  takeoverMs_ = durMs;
  forceNext_ = true;
}

// Pesca dal mazzo mescolato; quando è vuoto lo rimescola (Fisher-Yates) evitando
// che il primo nuovo elemento sia uguale all'ultimo mostrato.
int16_t Player::draw(uint8_t *bag, uint8_t &left, uint16_t n, int16_t &last) {
  if (n == 0) return -1;
  if (n > MAX_ITEMS) n = MAX_ITEMS;
  if (left == 0) {
    for (uint8_t i = 0; i < n; i++) bag[i] = i;
    for (int16_t i = n - 1; i > 0; i--) {
      int16_t j = rng_.range(0, i);
      uint8_t t = bag[i];
      bag[i] = bag[j];
      bag[j] = t;
    }
    left = (uint8_t)n;
    if (n > 1 && bag[left - 1] == last) {   // si pesca dalla coda
      uint8_t t = bag[left - 1];
      bag[left - 1] = bag[0];
      bag[0] = t;
    }
  }
  int16_t v = bag[--left];
  if (v >= (int16_t)n) {   // il numero di file è sceso: rimescola
    left = 0;
    return draw(bag, left, n, last);
  }
  last = v;
  return v;
}

Slot Player::nextSlot(uint32_t nowMs, const PlayerInputs &in) {
  Slot s;
  s.startMs = nowMs;

  if (takeover_) {                       // messaggio appena arrivato
    takeover_ = false;
    s.kind = SlotKind::Message;
    s.durMs = takeoverMs_;
    return s;
  }

  const Range &rc = in.night ? cfg.nightClock : cfg.dayClock;
  const Range &rx = in.night ? cfg.nightContent : cfg.dayContent;

  // Dopo un contenuto (o all'avvio) torna sempre l'orologio.
  if (!started_ || cur_.kind != SlotKind::Clock) {
    started_ = true;
    s.kind = SlotKind::Clock;
    s.durMs = (uint32_t)rng_.range(rc.minS, rc.maxS) * 1000;
    return s;
  }

  // Scelta del contenuto
  uint32_t k = contentCount_++;
  if (in.msgActive && in.specialToday) {
    uint32_t m = k % 3;
    if (m == 0) s.kind = SlotKind::Message;
    else if (m == 1) s.kind = SlotKind::Special;
  } else if (in.msgActive) {
    if (k % 2 == 0) s.kind = SlotKind::Message;
  } else if (in.specialToday) {
    if (k % 2 == 0) s.kind = SlotKind::Special;
  }

  if (s.kind == SlotKind::Clock) {       // contenuto normale: scena / scritta alternate
    bool scene = nextIsScene_;
    if (scene && in.nScenes == 0) scene = false;
    if (!scene && in.nScritte == 0) scene = in.nScenes > 0;
    if (in.nScenes == 0 && in.nScritte == 0) {
      // Nessun file: si resta sull'orologio
      s.kind = SlotKind::Clock;
      s.durMs = (uint32_t)rng_.range(rc.minS, rc.maxS) * 1000;
      return s;
    }
    if (scene) {
      s.kind = SlotKind::Scene;
      s.index = draw(sceneBag_, sceneLeft_, in.nScenes, lastScene_);
    } else {
      s.kind = SlotKind::Scritta;
      s.index = draw(scrittaBag_, scrittaLeft_, in.nScritte, lastScritta_);
    }
    nextIsScene_ = !scene;
  }
  s.durMs = (uint32_t)rng_.range(rx.minS, rx.maxS) * 1000;
  return s;
}

bool Player::tick(uint32_t nowMs, const PlayerInputs &in, Slot &out) {
  bool expired = started_ && (nowMs - cur_.startMs >= cur_.durMs);
  if (started_ && !expired && !forceNext_) return false;
  forceNext_ = false;
  cur_ = nextSlot(nowMs, in);
  out = cur_;
  return true;
}

}  // namespace core
