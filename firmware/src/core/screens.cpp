// =============================================================================
//  core/screens.cpp — Implementazione delle schermate
// =============================================================================
#include "screens.h"

#include "fonts.h"
#include "qrcode.h"

namespace core {

namespace {

// Nomi italiani in Latin-1 (\xEC = ì): i font coprono 0x20–0xFF.
const char *const kWeekdays[7] = {"domenica", "luned\xEC", "marted\xEC", "mercoled\xEC",
                                  "gioved\xEC", "venerd\xEC", "sabato"};
const char *const kMonths[12] = {"gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno",
                                 "luglio", "agosto", "settembre", "ottobre", "novembre", "dicembre"};

// Mini itoa (il codice condiviso non usa printf: compila anche senza libc completa).
char *appendInt(char *p, int v) {
  if (v < 0) {
    *p++ = '-';
    v = -v;
  }
  char tmp[6];
  int n = 0;
  do {
    tmp[n++] = (char)('0' + v % 10);
    v /= 10;
  } while (v && n < 6);
  while (n) *p++ = tmp[--n];
  *p = 0;
  return p;
}

char *appendStr(char *p, const char *s) {
  while (*s) *p++ = *s++;
  *p = 0;
  return p;
}

// Busta disegnata a mano (per l'avviso "messaggio per te").
void envelope(MonoCanvas &cv, int16_t x, int16_t y) {
  const float w = 22, h = 15, t = 2.0f;
  cv.thickLine(x, y, x + w, y, t);
  cv.thickLine(x + w, y, x + w, y + h, t);
  cv.thickLine(x + w, y + h, x, y + h, t);
  cv.thickLine(x, y + h, x, y, t);
  cv.thickLine(x, y, x + w / 2, y + h * 0.6f, t);
  cv.thickLine(x + w / 2, y + h * 0.6f, x + w, y, t);
}

// Geometria della schermata orologio
constexpr int16_t LINE_Y = 14, LINE_H = 30, LINE_BASE = 22;
constexpr int16_t TIME_Y = 48, TIME_H = 100, TIME_BASE = 92;
constexpr int16_t WX_Y = 160, WX_H = 76;
constexpr int16_t ICON_Y = 168, TXT_Y = 164, TXT_W = 152, TXT_H = 32;
constexpr int16_t ICON_GAP = 8;

}  // namespace

// =============================================================================
//  Orologio
// =============================================================================
void ClockScreen::begin(Sink &out, uint8_t *mem) {
  timeCv_ = {SCREEN, TIME_H, mem};
  mem += timeCv_.bytes();
  lineCv_ = {SCREEN, LINE_H, mem};
  mem += lineCv_.bytes();
  wxCv_ = {TXT_W, TXT_H * 2, mem};
  mem += wxCv_.bytes();
  iconCv_ = {ICON, ICON, (uint16_t *)mem};
  lastFrame_ = 0xFFFFFFFF;
  lastMinute_ = lastLineKey_ = lastWxKey_ = -1;
  lastIcon_ = 0;
  out.fillRect(0, 0, SCREEN, SCREEN, col::BLACK);
}

void ClockScreen::update(Sink &out, const ClockInfo &info, uint32_t ms) {
  // Ora: 4 fotogrammi di tremolio che si ripetono (uno ogni 300 ms), come le GIF.
  uint32_t frame = (ms / 300) % 4;
  int16_t minuteKey = info.timeValid ? info.hh * 60 + info.mm : -2;
  if (frame != lastFrame_ || minuteKey != lastMinute_) {
    lastFrame_ = frame;
    lastMinute_ = minuteKey;
    drawTime(out, info, frame);
  }

  // Riga di servizio: se c'è un messaggio, alterna data e avviso ogni 5 s.
  bool showMsg = info.msgActive && ((ms / 5000) % 2 == 1);
  int16_t lineKey = showMsg ? 999 : (info.timeValid ? info.mday * 13 + info.mon : 0);
  if (lineKey != lastLineKey_) {
    lastLineKey_ = lineKey;
    drawServiceLine(out, info, showMsg);
  }

  // Meteo: testo quando cambia, icona animata a ~12 fps.
  int16_t wxKey = info.wxValid ? (int16_t)(info.wmo * 200 + info.temp + 100 + (info.isDay ? 0 : 10000)) : -2;
  if (wxKey != lastWxKey_) {
    lastWxKey_ = wxKey;
    drawWeatherText(out, info);
    lastIcon_ = 0;
  }
  if (info.wxValid && (ms - lastIcon_ >= 80 || lastIcon_ == 0)) {
    lastIcon_ = ms ? ms : 1;
    drawWeatherIcon(iconCv_, wxFromWmo(info.wmo), !info.isDay, ms);
    iconCv_.push(out, groupX_, ICON_Y);
  }
}

void ClockScreen::drawTime(Sink &out, const ClockInfo &info, uint32_t frame) {
  char s[8];
  if (info.timeValid) {
    s[0] = (char)('0' + info.hh / 10);
    s[1] = (char)('0' + info.hh % 10);
    s[2] = ':';
    s[3] = (char)('0' + info.mm / 10);
    s[4] = (char)('0' + info.mm % 10);
    s[5] = 0;
  } else {
    memcpy(s, "--:--", 6);
  }
  timeCv_.clear();
  drawTextCentered(timeCv_, FONT_TIME, s, SCREEN / 2, TIME_BASE, mix(frame, 0xC10C), 1);
  timeCv_.push(out, 0, TIME_Y, col::INK, col::BLACK);
}

void ClockScreen::drawServiceLine(Sink &out, const ClockInfo &info, bool showMessage) {
  lineCv_.clear();
  if (showMessage) {
    const char *txt = "un messaggio per te";
    int16_t w = 22 + 10 + textWidth(FONT_UI_M, txt);
    int16_t x = (SCREEN - w) / 2;
    envelope(lineCv_, x, 7);
    drawText(lineCv_, FONT_UI_M, txt, x + 32, LINE_BASE);
    lineCv_.push(out, 0, LINE_Y, col::ACCENT, col::BLACK);
    return;
  }
  if (info.timeValid) {
    char s[40];
    char *p = appendStr(s, kWeekdays[info.wday % 7]);
    p = appendStr(p, " ");
    p = appendInt(p, info.mday);
    p = appendStr(p, " ");
    appendStr(p, kMonths[info.mon % 12]);
    drawTextCentered(lineCv_, FONT_UI_M, s, SCREEN / 2, LINE_BASE);
  }
  lineCv_.push(out, 0, LINE_Y, col::GREY, col::BLACK);
}

void ClockScreen::drawWeatherText(Sink &out, const ClockInfo &info) {
  out.fillRect(0, WX_Y, SCREEN, WX_H, col::BLACK);
  MonoCanvas temp = {TXT_W, TXT_H, wxCv_.buf};
  MonoCanvas desc = {TXT_W, TXT_H, wxCv_.buf + temp.bytes()};
  temp.clear();
  desc.clear();

  if (!info.wxValid) {
    drawTextCentered(desc, FONT_UI_M, "meteo in arrivo", TXT_W / 2, 22);
    desc.push(out, (SCREEN - TXT_W) / 2, WX_Y + 20, col::GREY, col::BLACK);
    return;
  }

  char t[8];
  char *p = appendInt(t, info.temp);
  *p++ = (char)0xB0;   // simbolo dei gradi in Latin-1
  *p = 0;
  char d[40];
  appendStr(d, wxDescription(info.wmo));
  fitText(FONT_UI_M, d, TXT_W);

  int16_t tw = textWidth(FONT_UI_L, t), dw = textWidth(FONT_UI_M, d);
  int16_t textW = tw > dw ? tw : dw;
  int16_t groupW = ICON + ICON_GAP + textW;
  groupX_ = (SCREEN - groupW) / 2;     // gruppo icona+testi centrato sull'asse

  drawText(temp, FONT_UI_L, t, 0, 25);
  drawText(desc, FONT_UI_M, d, 0, 22);
  int16_t tx = groupX_ + ICON + ICON_GAP;
  temp.push(out, tx, TXT_Y + 4, col::INK, col::BLACK);
  desc.push(out, tx, TXT_Y + TXT_H + 2, col::GREY, col::BLACK);
}

// =============================================================================
//  Messaggio a tutto schermo
// =============================================================================
static bool isAlnumLatin1(uint8_t c) {
  return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c >= 0xC0 ||
         c == 0x7F;   // il cuore conta come parola
}

void MessageScreen::layout(const char *text, bool hasSignature) {
  // Prova dal corpo più grande al più piccolo finché il testo sta nell'area.
  // Se il testo ha a capo manuali ("|"), il primo giro accetta solo i corpi in cui
  // ogni riga scritta da Edo sta intera; solo se nessuno va bene si torna a
  // spezzare le righe automaticamente (secondo giro).
  const HFont *fonts[4] = {&FONT_MSG_XL, &FONT_MSG_L, &FONT_MSG_M, &FONT_MSG_S};
  const int16_t maxW = 220;   // 10 px di margine per lato
  const int16_t areaTop = 18, areaH = hasSignature ? 182 : 204;
  const bool manualBreaks = strchr(text, '|') != nullptr;

  for (uint8_t pass = manualBreaks ? 0 : 1; pass < 2; pass++)
  for (uint8_t fi = 0; fi < 4; fi++) {
    const HFont &f = *fonts[fi];
    nLines_ = 0;
    bool ok = true;
    char cur[48] = "";
    const char *p = text;
    while (ok) {
      // prossima parola (separatori: spazio; "|" = a capo forzato)
      while (*p == ' ') p++;
      if (!*p) break;
      if (*p == '|') {
        if (nLines_ >= 6) { ok = false; break; }
        memcpy(lines_[nLines_++], cur, sizeof(cur));
        cur[0] = 0;
        p++;
        continue;
      }
      char word[48];
      uint8_t n = 0;
      while (*p && *p != ' ' && *p != '|' && n < 47) word[n++] = *p++;
      // Faccine e punteggiatura isolate (":)", "!", "?") restano attaccate alla
      // parola precedente, così non finiscono da sole su una riga (se ci stanno).
      const uint8_t n0 = n;
      const char *p0 = p;
      for (;;) {
        const char *q = p;
        while (*q == ' ') q++;
        const char *e = q;
        bool sym = *q && *q != '|';
        while (*e && *e != ' ' && *e != '|') {
          if (isAlnumLatin1((uint8_t)*e)) sym = false;
          e++;
        }
        if (!sym || n + 1 + (e - q) > 47) break;
        word[n++] = ' ';
        while (q < e) word[n++] = *q++;
        p = e;
      }
      word[n] = 0;
      if (n != n0 && textWidth(f, word) > maxW) {   // insieme non stanno: si separano
        n = n0;
        p = p0;
        word[n] = 0;
      }
      if (textWidth(f, word) > maxW) { ok = false; break; }
      char test[96];
      uint8_t cl = (uint8_t)strlen(cur);
      if (cl) {
        memcpy(test, cur, cl);
        test[cl] = ' ';
        memcpy(test + cl + 1, word, n + 1);
      } else {
        memcpy(test, word, n + 1);
      }
      if (strlen(test) < sizeof(cur) && textWidth(f, test) <= maxW) {
        memcpy(cur, test, strlen(test) + 1);
      } else {
        if (pass == 0 || nLines_ >= 6) { ok = false; break; }   // giro 0: niente a capo automatici
        memcpy(lines_[nLines_++], cur, sizeof(cur));
        memcpy(cur, word, n + 1);
      }
    }
    if (ok && cur[0]) {
      if (nLines_ >= 6) ok = false;
      else memcpy(lines_[nLines_++], cur, sizeof(cur));
    }
    step_ = (int16_t)(f.ascent * 13 / 10);
    int16_t blockH = f.ascent + (nLines_ - 1) * step_;
    if (ok && nLines_ > 0 && blockH <= areaH) {
      font_ = &f;
      baseline0_ = areaTop + (areaH - blockH) / 2 + f.ascent;
      jitter_ = fi <= 1 ? 2 : 1;
      return;
    }
  }
  // Testo troppo lungo anche nel corpo minimo: tronca l'ultima riga.
  font_ = fonts[3];
  if (nLines_ > 6) nLines_ = 6;
  fitText(*font_, lines_[nLines_ - 1], maxW);
  step_ = (int16_t)(font_->ascent * 13 / 10);
  baseline0_ = areaTop + font_->ascent;
  jitter_ = 1;
}

void MessageScreen::begin(Sink &out, uint8_t *mem, const char *text, const char *signature) {
  cv_ = {SCREEN, SCREEN, mem};
  sigCv_ = {SCREEN, 32, mem + cv_.bytes()};
  hasSig_ = signature && *signature;
  layout(text, hasSig_);
  sigCv_.clear();
  if (hasSig_) {
    int16_t w = textWidth(FONT_MSG_S, signature);
    drawText(sigCv_, FONT_MSG_S, signature, SCREEN - 18 - w, 26);
  }
  lastFrame_ = 0xFFFFFFFF;
  sigDrawn_ = false;
  out.fillRect(0, 0, SCREEN, SCREEN, col::BLACK);
}

void MessageScreen::update(Sink &out, uint32_t ms) {
  uint32_t frame = (ms / 110) % 4;   // stesso ritmo delle GIF (~9 fps, loop di 4)
  if (frame == lastFrame_) return;
  lastFrame_ = frame;
  cv_.clear();
  for (uint8_t i = 0; i < nLines_; i++) {
    drawTextCentered(cv_, *font_, lines_[i], SCREEN / 2, baseline0_ + i * step_, mix(frame, i * 7 + 1),
                     jitter_);
  }
  if (hasSig_) {
    // Si invia solo la parte di tela sopra la firma: inviarla intera ricopriva
    // la firma di nero a ogni fotogramma (= firma che lampeggia).
    MonoCanvas top = {SCREEN, 204, cv_.buf};
    top.push(out, 0, 0, col::INK, col::BLACK);
    if (!sigDrawn_) {   // la firma è ferma: basta disegnarla una volta
      sigCv_.push(out, 0, 204, col::ACCENT, col::BLACK);
      sigDrawn_ = true;
    }
  } else {
    cv_.push(out, 0, 0, col::INK, col::BLACK);
  }
}

// =============================================================================
//  Configurazione Wi-Fi con QR code
// =============================================================================
void SetupScreen::draw(Sink &out, uint8_t *mem, const char *apName) {
  out.fillRect(0, 0, SCREEN, SCREEN, col::BLACK);
  MonoCanvas txt = {SCREEN, 76, mem};
  txt.clear();
  drawTextCentered(txt, FONT_UI_M, "Non trovo il Wi-Fi :(", SCREEN / 2, 26);
  drawTextCentered(txt, FONT_UI_M, "Inquadra il QR col telefono", SCREEN / 2, 48);
  drawTextCentered(txt, FONT_UI_M, "e scegli la tua rete", SCREEN / 2, 70);
  txt.push(out, 0, 18, col::INK, col::BLACK);   // blocco testo+QR centrato in verticale

  // QR "WIFI:" → il telefono propone di collegarsi all'hotspot del cubo.
  char payload[64];
  char *p = appendStr(payload, "WIFI:S:");
  p = appendStr(p, apName);
  appendStr(p, ";T:nopass;;");
  QRCode qr;
  uint8_t *qrBuf = mem + txt.bytes() + 104 * 104 / 8;
  if (qrcode_initText(&qr, qrBuf, 3, ECC_LOW, payload) != 0) return;
  const int16_t scale = 3, quiet = 2;
  int16_t side = (qr.size + 2 * quiet) * scale;
  MonoCanvas q = {side, side, mem + txt.bytes()};
  q.clear();
  for (uint8_t y = 0; y < qr.size; y++)
    for (uint8_t x = 0; x < qr.size; x++)
      if (qrcode_getModule(&qr, x, y)) q.fillRect((x + quiet) * scale, (y + quiet) * scale, scale, scale);
  // Moduli neri su fondo bianco: i lettori QR vogliono il bordo chiaro.
  q.push(out, (SCREEN - side) / 2, 112, col::BLACK, col::INK);
}

void drawStatus(Sink &out, uint8_t *mem, const char *title, const char *line) {
  out.fillRect(0, 0, SCREEN, SCREEN, col::BLACK);
  MonoCanvas cv = {SCREEN, 90, mem};
  cv.clear();
  // Titolo nel corpo più grande che sta nella larghezza utile
  const HFont *tf = &FONT_MSG_M;
  if (textWidth(*tf, title) > 216) tf = &FONT_MSG_S;
  if (textWidth(*tf, title) > 216) tf = &FONT_UI_L;
  drawTextCentered(cv, *tf, title, SCREEN / 2, 60);
  cv.push(out, 0, 50, col::INK, col::BLACK);
  cv.clear();
  if (line && *line) drawTextCentered(cv, FONT_UI_M, line, SCREEN / 2, 30);
  MonoCanvas low = {SCREEN, 40, mem};
  low.push(out, 0, 150, col::GREY, col::BLACK);
}

}  // namespace core
