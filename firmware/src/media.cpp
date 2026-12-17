// =============================================================================
//  media.cpp — Decodifica JPG (TJpg_Decoder) e GIF (AnimatedGIF)
// -----------------------------------------------------------------------------
//  Il decoder GIF occupa ~25 KB di RAM: viene allocato solo mentre una GIF è a
//  schermo e liberato subito dopo (le schermate orologio/messaggio liberano la
//  loro memoria prima che parta una GIF, vedi main.cpp).
// =============================================================================
#include "media.h"

#include <AnimatedGIF.h>
#include <LittleFS.h>
#include <TJpg_Decoder.h>
#include <algorithm>
#include <new>

#include "display_hw.h"

namespace media {

namespace {

std::vector<String> gScenes, gScritte;

AnimatedGIF *gGif = nullptr;
File gGifFile;
uint32_t gNextFrameMs = 0;
int16_t gOffX = 0, gOffY = 0;

bool hasExt(const String &name, const char *ext) {
  String n = name;
  n.toLowerCase();
  return n.endsWith(ext);
}

// --- JPG ----------------------------------------------------------------------
bool jpgOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap) {
  if (y >= 240) return false;
  hw::gfx()->draw16bitRGBBitmap(x, y, bitmap, w, h);
  return true;
}

// --- GIF: accesso al file su LittleFS -----------------------------------------
void *gifOpen(const char *fname, int32_t *pSize) {
  gGifFile = LittleFS.open(fname, "r");
  if (!gGifFile) return nullptr;
  *pSize = gGifFile.size();
  return &gGifFile;
}
void gifClose(void *handle) {
  File *f = static_cast<File *>(handle);
  if (f) f->close();
}
int32_t gifRead(GIFFILE *pFile, uint8_t *pBuf, int32_t iLen) {
  File *f = static_cast<File *>(pFile->fHandle);
  int32_t n = iLen;
  if (pFile->iSize - pFile->iPos < iLen) n = pFile->iSize - pFile->iPos;
  if (n <= 0) return 0;
  n = f->read(pBuf, n);
  pFile->iPos = f->position();
  return n;
}
int32_t gifSeek(GIFFILE *pFile, int32_t pos) {
  File *f = static_cast<File *>(pFile->fHandle);
  f->seek(pos);
  pFile->iPos = (int32_t)f->position();
  return pFile->iPos;
}

// Disegna una riga della GIF rispettando trasparenza e "disposal".
void gifDraw(GIFDRAW *d) {
  uint16_t line[240];
  int16_t y = d->iY + d->y + gOffY;
  int16_t x = d->iX + gOffX;
  int16_t w = d->iWidth;
  if (y < 0 || y >= 240 || x >= 240) return;
  if (x + w > 240) w = 240 - x;
  uint8_t *s = d->pPixels;
  uint16_t *pal = d->pPalette;
  if (d->ucDisposalMethod == 2) {
    for (int16_t i = 0; i < w; i++)
      if (s[i] == d->ucTransparent) s[i] = d->ucBackground;
    d->ucHasTransparency = 0;
  }
  if (d->ucHasTransparency) {
    // Solo le "corse" di pixel opachi: i trasparenti lasciano il fotogramma sotto.
    uint8_t t = d->ucTransparent;
    int16_t i = 0;
    while (i < w) {
      while (i < w && s[i] == t) i++;
      int16_t start = i, n = 0;
      while (i < w && s[i] != t) line[n++] = pal[s[i++]];
      if (n) hw::gfx()->draw16bitRGBBitmap(x + start, y, line, n, 1);
    }
  } else {
    for (int16_t i = 0; i < w; i++) line[i] = pal[s[i]];
    hw::gfx()->draw16bitRGBBitmap(x, y, line, w, 1);
  }
}

}  // namespace

std::vector<String> list(const char *dir) {
  std::vector<String> out;
  File root = LittleFS.open(dir, "r");
  if (!root || !root.isDirectory()) return out;
  for (File f = root.openNextFile(); f; f = root.openNextFile()) {
    if (f.isDirectory()) continue;
    String n = f.name();
    int slash = n.lastIndexOf('/');
    if (slash >= 0) n = n.substring(slash + 1);
    out.push_back(String(dir) + "/" + n);
  }
  std::sort(out.begin(), out.end(), [](const String &a, const String &b) { return a < b; });
  return out;
}

void scan() {
  gScenes.clear();
  gScritte.clear();
  for (auto &p : list("/scene"))
    if (hasExt(p, ".jpg") || hasExt(p, ".jpeg") || hasExt(p, ".gif")) gScenes.push_back(p);
  for (auto &p : list("/scritte"))
    if (hasExt(p, ".gif") || hasExt(p, ".jpg")) gScritte.push_back(p);
  Serial.printf("[media] %u scene, %u scritte\n", gScenes.size(), gScritte.size());
}

uint16_t sceneCount() { return gScenes.size(); }
uint16_t scrittaCount() { return gScritte.size(); }
String scenePath(uint16_t i) { return i < gScenes.size() ? gScenes[i] : String(); }
String scrittaPath(uint16_t i) { return i < gScritte.size() ? gScritte[i] : String(); }

bool show(const String &path) {
  gifStop();
  hw::gfx()->fillScreen(0x0000);
  if (hasExt(path, ".jpg") || hasExt(path, ".jpeg")) {
    TJpgDec.setJpgScale(1);
    TJpgDec.setSwapBytes(false);
    TJpgDec.setCallback(jpgOutput);
    uint16_t w = 0, h = 0;
    TJpgDec.getFsJpgSize(&w, &h, path.c_str(), LittleFS);
    int16_t x = w < 240 ? (240 - w) / 2 : 0, y = h < 240 ? (240 - h) / 2 : 0;
    return TJpgDec.drawFsJpg(x, y, path.c_str(), LittleFS) == JDR_OK;
  }
  if (hasExt(path, ".gif")) {
    gGif = new (std::nothrow) AnimatedGIF();
    if (!gGif) {
      Serial.println(F("[gif] RAM insufficiente"));
      return false;
    }
    gGif->begin(LITTLE_ENDIAN_PIXELS);
    if (!gGif->open(path.c_str(), gifOpen, gifClose, gifRead, gifSeek, gifDraw)) {
      gifStop();
      return false;
    }
    int16_t cw = gGif->getCanvasWidth(), ch = gGif->getCanvasHeight();
    gOffX = cw < 240 ? (240 - cw) / 2 : 0;
    gOffY = ch < 240 ? (240 - ch) / 2 : 0;
    gNextFrameMs = 0;
    return true;
  }
  return false;
}

void gifUpdate(uint32_t nowMs) {
  if (!gGif || (int32_t)(nowMs - gNextFrameMs) < 0) return;
  int delayMs = 0;
  int r = gGif->playFrame(false, &delayMs);
  if (r < 0) {            // errore di decodifica: si ferma qui (resta l'ultimo fotogramma)
    gifStop();
    return;
  }
  if (r == 0) gGif->reset();   // fine del file: ricomincia (loop)
  if (delayMs < 20) delayMs = 20;
  gNextFrameMs = nowMs + delayMs;
}

void gifStop() {
  if (gGif) {
    gGif->close();
    delete gGif;
    gGif = nullptr;
  }
}

bool gifPlaying() { return gGif != nullptr; }

bool showBootImage() {
  if (!LittleFS.exists("/sys/boot.jpg")) return false;
  return show("/sys/boot.jpg");
}

}  // namespace media
