"""
fonts_gen.py — Converte i font a mano (TTF) in font bitmap 1-bit per il cubo.

Genera firmware/include/fonts_gen.h (array PROGMEM). Lo stesso file viene
compilato anche nel simulatore WebAssembly: l'anteprima nel browser usa quindi
gli stessi identici glifi del cubo.

Note:
  • Il tratto viene ingrossato come nelle GIF (stroke ≈ 2,25% del corpo).
  • Nanum Pen non ha le lettere accentate: le compongo (lettera base + accento a mano).
  • Codifica: Latin-1 (0x20–0xFF). Il firmware converte l'UTF-8 dei messaggi in Latin-1.

Uso:  python3 tools/fonts_gen.py   (dalla radice del repository)
"""
import base64
import json
import os
import unicodedata

from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTS = os.path.join(ROOT, "tools", "fonts")
NANUM = os.path.join(FONTS, "NanumPenScript-Regular.ttf")
PATRICK = os.path.join(FONTS, "PatrickHand-Regular.ttf")

ASCII = [chr(c) for c in range(0x20, 0x7F)]
LATIN1_LETTERS = [chr(c) for c in range(0xC0, 0x100) if chr(c) not in "×÷"]
HEART = "\x7f"   # cuore ❤: il firmware converte U+2764/U+2665 in questo codice
FULL = ASCII + LATIN1_LETTERS + ["°", HEART]

# nome C, file, corpo (px), caratteri, ingrossamento tratto (frazione del corpo)
SPECS = [
    ("FONT_TIME",  NANUM,   106, list("0123456789:- "), 0.0225),
    ("FONT_MSG_XL", NANUM,  96, FULL, 0.0225),
    ("FONT_MSG_L", NANUM,    74, FULL, 0.0225),
    ("FONT_MSG_M", NANUM,    56, FULL, 0.0225),
    ("FONT_MSG_S", NANUM,    42, FULL, 0.0225),
    ("FONT_UI_L",  PATRICK,  30, FULL, 0.0),
    ("FONT_UI_M",  PATRICK,  23, FULL, 0.0),
    ("FONT_UI_S",  PATRICK,  19, FULL, 0.0),
]

ACCENT_DIR = {"\u0300": 1, "\u0301": -1}   # grave / acuto


def render_glyph(font, cmap, ch, stroke):
    """Restituisce (bitmap 1-bit come lista di righe, w, h, xo, yo, adv)."""
    size = font.size
    pad = size
    img = Image.new("L", (size * 3, size * 3), 0)
    d = ImageDraw.Draw(img)
    ox, oy = pad, pad * 2          # origine sulla linea di base
    if ch == HEART:
        # cuore pieno disegnato a mano: due lobi + punta, alto come una maiuscola
        cap = size * 0.62
        r = cap * 0.29
        x0 = ox + stroke + 1
        top = oy - cap
        cx = x0 + 2 * r
        for lx in (x0 + r, x0 + 3 * r):
            d.ellipse([lx - r, top, lx + r, top + 2 * r], fill=255)
        d.polygon([(x0 + 0.08 * r, top + 1.35 * r), (x0 + 3.92 * r, top + 1.35 * r), (cx, oy)], fill=255)
        adv = 4 * r + 2 * stroke + 2
    elif ord(ch) in cmap:
        d.text((ox, oy), ch, font=font, fill=255, anchor="ls", stroke_width=stroke, stroke_fill=255)
        adv = font.getlength(ch)
    else:
        decomp = unicodedata.normalize("NFD", ch)
        base = decomp[0]
        if ord(base) not in cmap:
            return None
        d.text((ox, oy), base, font=font, fill=255, anchor="ls", stroke_width=stroke, stroke_fill=255)
        adv = font.getlength(base)
        l, t, r, b = font.getbbox(base, anchor="ls")
        cx = ox + (l + r) / 2
        top = oy + t - max(2, stroke) - size * 0.05
        h = size * 0.12
        w = max(2, int(stroke * 2.2) or 2)
        for mark in decomp[1:]:
            if mark in ACCENT_DIR:
                dx = h * 0.55 * ACCENT_DIR[mark]
                d.line([(cx - dx, top - h), (cx + dx, top)], fill=255, width=w)
            elif mark == "\u0302":   # circonflesso
                d.line([(cx - h * 0.6, top), (cx, top - h), (cx + h * 0.6, top)], fill=255, width=w)
            elif mark == "\u0308":   # dieresi
                rr = max(2, w)
                for sx in (-0.45, 0.45):
                    d.ellipse([cx + sx * h - rr, top - h * 0.5 - rr, cx + sx * h + rr, top - h * 0.5 + rr], fill=255)
            # altri segni (tilde, cediglia…) ignorati: resta la lettera base
    bbox = img.point(lambda v: 255 if v > 110 else 0).getbbox()
    adv = int(round(adv)) + (stroke if stroke else 0)
    if bbox is None:            # spazio
        return dict(rows=[], w=0, h=0, xo=0, yo=0, adv=adv)
    x0, y0, x1, y1 = bbox
    crop = img.crop(bbox)
    w, h = crop.size
    px = crop.load()
    rows = [[1 if px[x, y] > 110 else 0 for x in range(w)] for y in range(h)]
    return dict(rows=rows, w=w, h=h, xo=x0 - ox, yo=y0 - oy, adv=adv)


def build_font(name, path, size, chars, stroke_ratio):
    font = ImageFont.truetype(path, size)
    cmap = set(TTFont(path).getBestCmap())
    stroke = int(round(size * stroke_ratio))
    glyphs, bits = [], []
    ascent = 0
    for ch in sorted(set(chars), key=ord):
        if ord(ch) > 0xFF:
            continue
        g = render_glyph(font, cmap, ch, stroke)
        if g is None:
            continue
        off = len(bits)
        for row in g["rows"]:
            bits.extend(row)
        glyphs.append(dict(code=ord(ch), w=g["w"], h=g["h"], xo=g["xo"], yo=g["yo"], adv=g["adv"], off=off))
        if ch.isalpha() and ch.isupper() and ch.isascii():
            ascent = max(ascent, -g["yo"])
    if not ascent:  # font solo cifre
        ascent = max(-g["yo"] for g in glyphs if g["h"])
    # bit → byte (MSB first, flusso continuo come i font GFX)
    data = bytearray((len(bits) + 7) // 8)
    for i, b in enumerate(bits):
        if b:
            data[i >> 3] |= 0x80 >> (i & 7)
    line_h = int(round(size * 0.92))
    return dict(name=name, size=size, ascent=ascent, lineH=line_h, glyphs=glyphs, data=bytes(data))


def emit_c(fonts, out):
    with open(out, "w") as f:
        f.write("// File GENERATO da tools/fonts_gen.py — non modificare a mano.\n// Va incluso in UN SOLO file (core/fonts.cpp); gli altri usano core/fonts.h.\n")
        f.write("#pragma once\n#include \"hfont.h\"\n\n")
        for ft in fonts:
            n = ft["name"]
            f.write(f"// {n}: corpo {ft['size']} px, {len(ft['glyphs'])} glifi, {len(ft['data'])} byte\n")
            f.write(f"static const uint8_t {n}_bits[] PROGMEM = {{")
            for i, b in enumerate(ft["data"]):
                if i % 24 == 0:
                    f.write("\n  ")
                f.write(f"0x{b:02X},")
            f.write("\n};\n")
            f.write(f"static const HGlyph {n}_glyphs[] PROGMEM = {{\n")
            for g in ft["glyphs"]:
                f.write(f"  {{{g['code']}, {g['w']}, {g['h']}, {g['xo']}, {g['yo']}, {g['adv']}, {g['off']}}},\n")
            f.write("};\n")
            f.write(f"extern const HFont {n} = {{{n}_bits, {n}_glyphs, {len(ft['glyphs'])}, "
                    f"{ft['ascent']}, {ft['lineH']}}};\n\n")


def emit_js(fonts, out):
    js = {}
    for ft in fonts:
        js[ft["name"]] = dict(ascent=ft["ascent"], lineH=ft["lineH"],
                              glyphs=[[g["code"], g["w"], g["h"], g["xo"], g["yo"], g["adv"], g["off"]]
                                      for g in ft["glyphs"]],
                              bits=base64.b64encode(ft["data"]).decode())
    with open(out, "w") as f:
        f.write("// File GENERATO da tools/fonts_gen.py — stessi glifi del firmware.\n")
        f.write("window.HFONTS = " + json.dumps(js, separators=(",", ":")) + ";\n")


if __name__ == "__main__":
    fonts = [build_font(*s) for s in SPECS]
    emit_c(fonts, os.path.join(ROOT, "firmware", "include", "fonts_gen.h"))
    tot = sum(len(f["data"]) + len(f["glyphs"]) * 12 for f in fonts)
    for f in fonts:
        print(f"{f['name']:12s} {len(f['glyphs']):4d} glifi  {len(f['data'])/1024:6.1f} KB  ascent {f['ascent']}")
    print(f"Totale flash font: {tot/1024:.1f} KB")
