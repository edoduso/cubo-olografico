"""
scritte.py — GIF "tremolanti" con scritte bianche a mano su fondo nero
per il cubo olografico HelloCubic-Lite (240x240, nero = trasparente).

Effetto "line boil": ogni fotogramma ridisegna la stessa scritta con
piccole deformazioni casuali (spostamento, rotazione delle lettere,
bordi irregolari), come un'animazione disegnata a mano.

Uso:
    python3 scritte.py "CHE|SCHIFO" --font fonts/NanumPenScript-Regular.ttf --out che-schifo.gif
"""
import argparse
import os
import unicodedata

import cv2
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

SIZE = 240          # risoluzione del cubo
MARGIN = 22         # margine minimo dal bordo
FRAMES = 4          # fotogrammi del loop
FRAME_MS = 110      # ~9 fps: tremolio visibile ma non fastidioso
SUPERSAMPLE = 3     # disegno a 3x e riduco: bordi puliti dopo il resize
LINE_SPACING = 0.74 # interlinea in frazione del corpo: il font ha maiuscole basse
ACCENTS = {"\u0300": 1, "\u0301": -1}  # accento grave / acuto → verso del tratto


class Glyphs:
    """Sceglie come disegnare ogni carattere:
    - font a mano principale;
    - vocali accentate assenti nel font (es. È): lettera base + accento tracciato a mano;
    - emoji: font emoji monocromatico (Noto Emoji), così prendono lo stesso tratto bianco.
    """

    EMOJI_FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fonts", "NotoEmoji.ttf")
    EMOJI_SCALE = 0.78   # le emoji del font sono più grandi delle maiuscole: le riallineo

    def __init__(self, font_path, size):
        self.font = ImageFont.truetype(font_path, size)
        self.size = size
        self.cmap = set(TTFont(font_path).getBestCmap())
        self.emoji = None
        if os.path.exists(self.EMOJI_FONT):
            self.emoji = ImageFont.truetype(self.EMOJI_FONT, int(size * self.EMOJI_SCALE))
            self.emoji_cmap = set(TTFont(self.EMOJI_FONT).getBestCmap())

    def kind(self, ch):
        if ord(ch) in self.cmap:
            return "font"
        base = unicodedata.normalize("NFD", ch)
        if len(base) == 2 and ord(base[0]) in self.cmap and base[1] in ACCENTS:
            return "accent"
        if self.emoji and ord(ch) in self.emoji_cmap:
            return "emoji"
        raise ValueError(f"carattere non disegnabile: {ch!r}")

    def length(self, text):
        total = 0
        for ch in text:
            k = self.kind(ch)
            if k == "font":
                total += self.font.getlength(ch)
            elif k == "accent":
                total += self.font.getlength(unicodedata.normalize("NFD", ch)[0])
            else:
                total += self.emoji.getlength(ch) * 1.05
        return total

    def draw(self, draw, xy, ch, stroke):
        x, y = xy
        k = self.kind(ch)
        if k == "font":
            draw.text((x, y), ch, font=self.font, fill=255, stroke_width=stroke, stroke_fill=255)
        elif k == "accent":
            base, mark = unicodedata.normalize("NFD", ch)
            draw.text((x, y), base, font=self.font, fill=255, stroke_width=stroke, stroke_fill=255)
            # Accento tracciato come un colpo di pennello sopra la lettera
            l, t, r, b = self.font.getbbox(base)
            cx = x + (l + r) / 2
            top = y + t - stroke - self.size * 0.06
            h = self.size * 0.13
            dx = h * 0.55 * ACCENTS[mark]          # grave: \  acuto: /
            draw.line([(cx - dx, top - h), (cx + dx, top)], fill=255, width=int(stroke * 2.2))
        else:
            # Emoji centrate sull'altezza delle maiuscole
            off = (self.size - self.emoji.size) * 0.35
            draw.text((x, y + off), ch, font=self.emoji, fill=255,
                      stroke_width=stroke, stroke_fill=255)


def clean_text(text):
    """Toglie modificatori del tono della pelle, selettori di variante e ZWJ:
    in un disegno bianco su nero non hanno significato."""
    return "".join(c for c in text
                   if not (0x1F3FB <= ord(c) <= 0x1F3FF) and c not in "\ufe0f\u200d")


def layout_lines(text, font_path, max_w, max_h):
    """Va a capo sulle parole e sceglie la dimensione di font più grande che sta.
    Il carattere "|" forza un a capo (es. "CHE|SCHIFO")."""
    for size in range(720, 20, -6):
        g = Glyphs(font_path, size)
        lines = []
        for block in text.split("|"):
            cur = ""
            for w in block.split():
                test = (cur + " " + w).strip()
                if g.length(test) <= max_w or not cur:
                    cur = test
                else:
                    lines.append(cur)
                    cur = w
            lines.append(cur)
        line_h = size * LINE_SPACING
        if max(g.length(l) for l in lines) <= max_w and line_h * len(lines) <= max_h:
            return g, lines, line_h
    raise ValueError("testo troppo lungo")


def render_frame(text, font_path, rng, stroke_ratio):
    S = SIZE * SUPERSAMPLE
    inner = (SIZE - 2 * MARGIN) * SUPERSAMPLE
    g, lines, line_h = layout_lines(text, font_path, inner, inner)
    font = g.font
    # Spessore proporzionale al corpo: stesso "pennarello" per parole corte e lunghe
    stroke = max(2, round(font.size * stroke_ratio))
    canvas = Image.new("L", (S, S), 0)

    total_h = line_h * len(lines)
    y0 = (S - total_h) / 2
    for li, line in enumerate(lines):
        # Lettera per lettera: ognuna con il suo piccolo tremolio
        x = (S - g.length(line)) / 2
        y = y0 + li * line_h
        for ch in line:
            adv = g.length(ch)
            if ch != " ":
                pad = int(font.size * 0.6)
                tile = Image.new("L", (int(adv) + 2 * pad, int(line_h) + 2 * pad), 0)
                g.draw(ImageDraw.Draw(tile), (pad, pad), ch, stroke)
                tile = tile.rotate(rng.uniform(-3, 3), resample=Image.BICUBIC)
                dx = rng.uniform(-1.2, 1.2) * SUPERSAMPLE
                dy = rng.uniform(-1.2, 1.2) * SUPERSAMPLE
                canvas.paste(255, (int(x - pad + dx), int(y - pad + dy)), tile)
            x += adv

    a = np.array(canvas)
    # Centra sull'ingombro reale dei tratti (il font ha spazi interni irregolari)
    ys, xs = np.nonzero(a)
    if len(xs):
        shift_x = (S - 1) / 2 - (xs.min() + xs.max()) / 2
        shift_y = (S - 1) / 2 - (ys.min() + ys.max()) / 2
        M = np.float32([[1, 0, shift_x], [0, 1, shift_y]])
        a = cv2.warpAffine(a, M, (S, S), flags=cv2.INTER_NEAREST, borderValue=0)
    # Deformazione morbida (rumore a bassa frequenza): il tratto "respira"
    h, w = a.shape
    def smooth_noise(scale):
        n = rng.standard_normal((h // 40 + 2, w // 40 + 2)).astype(np.float32)
        return cv2.resize(n, (w, h), interpolation=cv2.INTER_CUBIC) * scale
    gx, gy = np.meshgrid(np.arange(w, dtype=np.float32), np.arange(h, dtype=np.float32))
    a = cv2.remap(a, gx + smooth_noise(0.9 * SUPERSAMPLE), gy + smooth_noise(0.9 * SUPERSAMPLE),
                  cv2.INTER_LINEAR, borderValue=0)
    # Bordi grezzi: rumore fine sulla soglia, come pennarello su carta
    grain = rng.uniform(-45, 45, a.shape).astype(np.float32)
    grain = cv2.GaussianBlur(grain, (0, 0), 1.0)
    a = np.where(a.astype(np.float32) + grain > 128, 255, 0).astype(np.uint8)
    a = cv2.resize(a, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    # Solo bianco o nero puro: nel prisma il grigio diventerebbe alone
    a = np.where(a > 110, 255, 0).astype(np.uint8)
    return Image.fromarray(a, "L")


def build(text, font_path, out, stroke_ratio=0.03, seed=7):
    rng = np.random.default_rng(seed)
    frames = [render_frame(clean_text(text).upper(), font_path, rng, stroke_ratio).convert("P") for _ in range(FRAMES)]
    frames[0].save(out, save_all=True, append_images=frames[1:], duration=FRAME_MS,
                   loop=0, optimize=True, disposal=1)
    return frames


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("text")
    p.add_argument("--font", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--stroke", type=float, default=0.03,
                   help="spessore aggiunto al tratto, in frazione del corpo del font")
    args = p.parse_args()
    build(args.text, args.font, args.out, args.stroke)
