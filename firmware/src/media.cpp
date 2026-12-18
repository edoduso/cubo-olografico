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

#include "core/gfx.h"
#include "display_hw.h"

namespace media {

namespace {

std::vector<String> gScenes, gScritte;

AnimatedGIF *gGif = nullptr;
File gGifFile;
uint32_t gNextFrameMs = 0;
int16_t gOffX = 0, gOffY = 0;

// --- Animazioni .mono (scritte): 1 bit/pixel, 7,2 KB di RAM invece dei ~24 KB del
//     decoder GIF. Formato descritto in tools/gif2mono.py.
struct MonoAnim {
  File f;
  uint8_t frames = 0, cur = 0;
  uint16_t delayMs = 110;
  uint32_t dataStart = 0;
  uint8_t *buf = nullptr;     // 240×240 bit
  uint32_t nextMs = 0;
} gMono;
constexpr uint16_t MONO_BYTES = 240 / 8 * 240;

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

// Legge un fotogramma compresso (PackBits) direttamente dal file nel buffer.
bool monoReadFrame() {
  uint8_t hdr[2];
  if (gMono.f.read(hdr, 2) != 2) return false;
  int32_t left = hdr[0] | (hdr[1] << 8);
  uint8_t chunk[128];
  uint16_t out = 0;
  auto next = [&](uint8_t &b) -> bool {
    if (left <= 0) return false;
    left--;
    return gMono.f.read(&b, 1) == 1;
  };
  while (out < MONO_BYTES) {
    uint8_t c;
    if (!next(c)) return false;
    if (c < 128) {
      uint16_t n = c + 1;
      if (n > left || out + n > MONO_BYTES) return false;
      if (gMono.f.read(chunk, n) != n) return false;
      left -= n;
      memcpy(gMono.buf + out, chunk, n);
      out += n;
    } else {
      uint8_t v;
      if (!next(v)) return false;
      uint16_t n = 257 - c;
      if (out + n > MONO_BYTES) return false;
      memset(gMono.buf + out, v, n);
      out += n;
    }
  }
  if (left > 0) gMono.f.seek(left, SeekCur);
  return true;
}

void monoStop() {
  if (gMono.f) gMono.f.close();
  free(gMono.buf);
  gMono.buf = nullptr;
}

bool monoStart(const String &path) {
  gMono.f = LittleFS.open(path, "r");
  if (!gMono.f) return false;
  uint8_t h[11];
  if (gMono.f.read(h, 11) != 11 || memcmp(h, "HMO1", 4) != 0) {
    monoStop();
    return false;
  }
  gMono.frames = h[4];
  gMono.delayMs = h[9] | (h[10] << 8);
  if (gMono.delayMs < 40) gMono.delayMs = 40;
  gMono.dataStart = gMono.f.position();
  gMono.cur = 0;
  gMono.nextMs = 0;
  gMono.buf = (uint8_t *)malloc(MONO_BYTES);
  if (!gMono.buf || !gMono.frames) {
    monoStop();
    return false;
  }
  return true;
}

void monoUpdate(uint32_t nowMs) {
  if (!gMono.buf || (int32_t)(nowMs - gMono.nextMs) < 0) return;
  if (gMono.cur == 0) gMono.f.seek(gMono.dataStart, SeekSet);
  if (!monoReadFrame()) {   // file danneggiato: si ferma sull'ultimo fotogramma valido
    monoStop();
    return;
  }
  core::MonoCanvas cv = {240, 240, gMono.buf};
  cv.push(hw::sink(), 0, 0, core::col::INK, core::col::BLACK);
  gMono.cur = (gMono.cur + 1) % gMono.frames;
  gMono.nextMs = nowMs + gMono.delayMs;
}

constexpr uint32_t kBootFrameMs = 110;   // ritmo dell'animazione di avvio (come le scritte)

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
    if (hasExt(p, ".mono") || hasExt(p, ".gif") || hasExt(p, ".jpg")) gScritte.push_back(p);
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
  if (hasExt(path, ".mono")) return monoStart(path);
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
  monoUpdate(nowMs);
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
  monoStop();
  if (gGif) {
    gGif->close();
    delete gGif;
    gGif = nullptr;
  }
}

bool gifPlaying() { return gGif != nullptr || gMono.buf != nullptr; }

// Disegna un JPG 240×240 senza pulire prima lo schermo (niente sfarfallio tra fotogrammi).
static bool drawJpgFrame(const String &path) {
  TJpgDec.setJpgScale(1);
  TJpgDec.setSwapBytes(false);
  TJpgDec.setCallback(jpgOutput);
  return TJpgDec.drawFsJpg(0, 0, path.c_str(), LittleFS) == JDR_OK;
}

bool showBootImage(uint32_t animMs) {
  // 1) animazione: /sys/boot/*.jpg in ordine alfabetico, ripetuta per animMs,
  //    poi resta l'ultimo fotogramma mentre il cubo si collega al Wi-Fi.
  std::vector<String> frames = list("/sys/boot");
  frames.erase(std::remove_if(frames.begin(), frames.end(),
                              [](const String &p) { return !hasExt(p, ".jpg"); }),
               frames.end());
  if (!frames.empty()) {
    gifStop();
    const uint32_t start = millis();
    size_t i = 0;
    do {
      uint32_t t0 = millis();
      drawJpgFrame(frames[i]);
      i = (i + 1) % frames.size();
      while (millis() - t0 < kBootFrameMs) yield();   // decodifica inclusa nel tempo del fotogramma
    } while (millis() - start < animMs || i != 0);     // finisce sempre a fine giro
    return true;
  }
  // 2) immagine fissa
  if (!LittleFS.exists("/sys/boot.jpg")) return false;
  return show("/sys/boot.jpg");
}

}  // namespace media
