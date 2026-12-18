// =============================================================================
//  media.h — Contenuti su file: scene (JPG/GIF) e scritte (GIF)
// -----------------------------------------------------------------------------
//  Cartelle sul filesystem del cubo:
//    /scene    immagini Ghibli (.jpg statiche o .gif animate)
//    /scritte  scritte tremolanti (.mono consigliato, vedi tools/gif2mono.py; anche .gif)
//    /sys      config.json, boot.jpg o boot/ (animazione), stato dei messaggi
// =============================================================================
#pragma once
#include <Arduino.h>
#include <vector>

namespace media {

void scan();                          // rilegge le cartelle (dopo upload/cancellazioni)
uint16_t sceneCount();
uint16_t scrittaCount();
String scenePath(uint16_t i);
String scrittaPath(uint16_t i);
std::vector<String> list(const char *dir);

// Mostra un file a tutto schermo. Per GIF e .mono avvia la riproduzione, che poi
// va fatta avanzare con gifUpdate() fino a gifStop().
bool show(const String &path);
void gifUpdate(uint32_t nowMs);
void gifStop();
bool gifPlaying();

// Avvio: animazione /sys/boot/*.jpg (per animMs, poi resta l'ultimo fotogramma)
// oppure, se manca, l'immagine fissa /sys/boot.jpg.
bool showBootImage(uint32_t animMs = 4000);

}  // namespace media
