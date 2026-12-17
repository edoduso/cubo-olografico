"""
biglietto.py — Biglietto di istruzioni del cubo, formato A6 (105x148 mm) a 300 dpi.
Due varianti: "carta" (inchiostro nero su carta chiara) e "notte" (bianco su nero,
come le scritte sul cubo). Tratti e doodle sono "tremolati" per sembrare a mano.
"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

W, H = 1240, 1748            # A6 a 300 dpi
M = 95                       # margine
# Titoli col font a penna delle GIF; corpo con un font a mano che ha le lettere accentate
FONT = "fonts/NanumPenScript-Regular.ttf"
rng = np.random.default_rng(4)

THEMES = {
    # A: penna su carta chiara — titoli Nanum Pen, testo Patrick Hand
    "carta": dict(bg=(247, 242, 231), ink=(28, 28, 30), accent=(214, 120, 40), soft=(120, 112, 100),
                  title="fonts/NanumPenScript-Regular.ttf", body="fonts/PatrickHand-Regular.ttf",
                  sizes=(132, 54, 66, 48), lh=52),
    # B: pennarello bianco su nero, come le scritte del cubo — tutto Gochi Hand
    "notte": dict(bg=(8, 8, 8), ink=(245, 245, 240), accent=(255, 214, 110), soft=(160, 160, 150),
                  title="fonts/GochiHand-Regular.ttf", body="fonts/GochiHand-Regular.ttf",
                  sizes=(112, 50, 60, 46), lh=50),
}

STEPS = [
    ("ATTACCALO", "Usa il suo cavo. Con altri cavi può sfarfallare: non è posseduto, è il cavo."),
    ("WI-FI", "La prima volta a casa tua non conosce la rete e crea un Wi-Fi chiamato GIFTV. "
              "Collegati col telefono, apri 192.168.4.1, scegli la tua rete e metti la password. Fatto."),
    ("GUARDALO", "Un po' di ora, un po' di ricordi. In loop. Per sempre."),
    ("IL NERO", "È trasparente: è un ologramma, non un televisore rotto."),
    ("SE QUALCOSA NON VA", "MASSIMA CALMA. Poi scrivi a Edo."),
]


def wobbly(draw, pts, color, width, amp=2.2):
    """Linea "a mano": spezzata con piccole deviazioni casuali."""
    out = []
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        n = max(2, int(math.hypot(x1 - x0, y1 - y0) / 14))
        for i in range(n):
            t = i / n
            out.append((x0 + (x1 - x0) * t + rng.normal(0, amp * 0.4),
                        y0 + (y1 - y0) * t + rng.normal(0, amp * 0.4)))
    out.append(pts[-1])
    draw.line(out, fill=color, width=width, joint="curve")


def circle(draw, cx, cy, r, color, width):
    pts = [(cx + (r + rng.normal(0, 1.5)) * math.cos(a), cy + (r + rng.normal(0, 1.5)) * math.sin(a))
           for a in np.linspace(-0.3, 2 * math.pi + 0.15, 40)]   # si chiude "sbavando" come a mano
    draw.line(pts, fill=color, width=width, joint="curve")


def star(draw, cx, cy, r, color, width):
    for a in (0, math.pi / 2, math.pi / 4, 3 * math.pi / 4):
        k = 1 if a in (0, math.pi / 2) else 0.55
        dx, dy = math.cos(a) * r * k, math.sin(a) * r * k
        wobbly(draw, [(cx - dx, cy - dy), (cx + dx, cy + dy)], color, width, 1)


def cube(draw, x, y, s, color, width):
    """Cubo in assonometria, con un'isoletta dentro."""
    d = s * 0.38
    front = [(x, y), (x + s, y), (x + s, y + s), (x, y + s), (x, y)]
    wobbly(draw, front, color, width)
    wobbly(draw, [(x, y), (x + d, y - d), (x + s + d, y - d), (x + s, y)], color, width)
    wobbly(draw, [(x + s + d, y - d), (x + s + d, y + s - d), (x + s, y + s)], color, width)
    # isoletta fluttuante
    cx, cy = x + s / 2, y + s * 0.52
    wobbly(draw, [(cx - s * 0.25, cy), (cx + s * 0.25, cy), (cx + s * 0.08, cy + s * 0.2),
                  (cx - s * 0.06, cy + s * 0.2), (cx - s * 0.25, cy)], color, width - 1)
    wobbly(draw, [(cx - s * 0.05, cy), (cx - s * 0.05, cy - s * 0.18)], color, width - 1)
    circle(draw, cx - s * 0.05, cy - s * 0.24, s * 0.08, color, width - 1)


def wifi(draw, cx, cy, r, color, width):
    for k in (1, 0.66, 0.33):
        pts = [(cx + r * k * math.cos(a), cy + r * k * math.sin(a)) for a in np.linspace(-2.4, -0.74, 12)]
        wobbly(draw, pts, color, width, 0.8)
    draw.ellipse([cx - 6, cy - 6, cx + 6, cy + 6], fill=color)


def wrap(text, font, max_w):
    lines, cur = [], ""
    for w in text.split():
        t = (cur + " " + w).strip()
        if font.getlength(t) <= max_w:
            cur = t
        else:
            lines.append(cur)
            cur = w
    lines.append(cur)
    return lines


def render(theme_name, out):
    th = THEMES[theme_name]
    img = Image.new("RGB", (W, H), th["bg"])
    d = ImageDraw.Draw(img)
    ts, ss, hs, bs = th["sizes"]
    title_f = ImageFont.truetype(th["title"], ts)
    sub_f = ImageFont.truetype(th["body"], ss)
    head_f = ImageFont.truetype(th["title"], hs)
    body_f = ImageFont.truetype(th["body"], bs)
    lh = th["lh"]

    # --- Testata -----------------------------------------------------------
    d.text((M, M - 10), "ISTRUZIONI", font=title_f, fill=th["ink"])
    d.text((M, M + ts * 0.8), "PER L'USO", font=title_f, fill=th["ink"])
    d.text((M + 4, M + 238), "(da leggere prima di chiamare Edo)", font=sub_f, fill=th["soft"])
    cube(d, W - M - 290, M + 70, 190, th["ink"], 6)
    star(d, W - M - 330, M + 30, 22, th["accent"], 5)
    star(d, W - M - 40, M + 270, 16, th["accent"], 4)
    wobbly(d, [(M, M + 320), (W - M, M + 318)], th["ink"], 4, 3)

    # --- Passi -------------------------------------------------------------
    y = M + 370
    text_x = M + 110
    for i, (head, body) in enumerate(STEPS, 1):
        circle(d, M + 38, y + 42, 36, th["accent"], 5)
        d.text((M + 38, y + 44), str(i), font=head_f, fill=th["ink"], anchor="mm")
        d.text((text_x, y), head, font=head_f, fill=th["ink"])
        if head == "WI-FI":
            wifi(d, text_x + head_f.getlength(head) + 55, y + 52, 40, th["accent"], 4)
        y += hs
        for line in wrap(body, body_f, W - text_x - M):
            d.text((text_x, y), line, font=body_f, fill=th["ink"])
            y += lh
        y += 26

    # --- Chiusura ----------------------------------------------------------
    wobbly(d, [(M, H - M - 120), (W - M, H - M - 122)], th["ink"], 3, 3)
    d.text((M, H - M - 95), "Garanzia: a vita.", font=head_f, fill=th["ink"])
    d.text((M, H - M - 30), "Esclusi i casi di SAH.", font=body_f, fill=th["soft"])
    d.text((W - M, H - M - 40), "Edo", font=ImageFont.truetype(th["title"], 120), fill=th["accent"], anchor="rm")
    img.save(out, dpi=(300, 300))
    return y


if __name__ == "__main__":
    for name in THEMES:
        end = render(name, f"biglietto-{name}.png")
        print(name, "fine testo a y =", end, "(limite", H - M - 140, ")")
