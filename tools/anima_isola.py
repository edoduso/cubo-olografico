"""
anima_isola.py — Trasforma un'illustrazione "isola fluttuante" in:
  • un JPG statico 240x240 per l'album del cubo
  • una GIF animata leggera (l'isola ondeggia, lucciole opzionali)

Passaggi:
  1. Maschera dell'isola: tutto ciò che non è isola diventa nero PURO
     (nel prisma il "quasi nero" generato dall'AI apparirebbe come un velo grigio).
  2. Ritaglio centrato con margine, ridimensionamento a 240x240.
  3. Animazione: spostamento verticale sinusoidale + particelle luminose.
  4. GIF a palette condivisa, per tenere basso il peso (spazio sul cubo ~1 MB).

Uso:
    python3 anima_isola.py input.png --out-prefix ghibli/01-arrampicata --fireflies 7   # ~60 KB
    python3 anima_isola.py input.png --out-prefix ghibli/01-arrampicata --bob           # ~170 KB
"""
import argparse
import math

import cv2
import numpy as np
from PIL import Image

SIZE = 240
FILL = 0.90          # l'isola occupa il 90% del lato lungo (resta spazio per l'oscillazione)
BOB_PX = 2           # ampiezza dell'ondeggiamento, in pixel del cubo (pesa: ~170 KB)
LOOP_FRAMES = 24     # fotogrammi di un ciclo completo
FRAME_MS = 90        # ~2,2 s per ciclo: lento, "respira"
GIF_COLORS = 128     # 128 colori: buon compromesso qualità/peso
GLOW = (255, 236, 150)  # colore delle lucciole (giallo caldo)
BLACK_CUTOFF = 30    # luminanza sotto cui lo sfondo è considerato nero


def island_mask(rgb):
    """Maschera morbida dell'isola: componente principale + bordi sfumati."""
    lum = rgb.mean(axis=2)
    small = cv2.resize((lum > BLACK_CUTOFF).astype(np.uint8) * 255, (512, 512),
                       interpolation=cv2.INTER_AREA)
    small = (small > 60).astype(np.uint8)
    k = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))
    small = cv2.morphologyEx(small, cv2.MORPH_CLOSE, k, iterations=2)
    small = cv2.morphologyEx(small, cv2.MORPH_OPEN, k)
    # Tiene i pezzi grandi (isola) e scarta il rumore di fondo
    n, labels, stats, _ = cv2.connectedComponentsWithStats(small, 8)
    keep = np.zeros_like(small)
    biggest = stats[1:, cv2.CC_STAT_AREA].max() if n > 1 else 0
    for i in range(1, n):
        if stats[i, cv2.CC_STAT_AREA] > 0.002 * biggest:
            keep[labels == i] = 1
    keep = cv2.dilate(keep, k, iterations=1)
    mask = cv2.resize(keep.astype(np.float32), rgb.shape[1::-1], interpolation=cv2.INTER_LINEAR)
    return cv2.GaussianBlur(mask, (0, 0), 3)


def prepare(path):
    """Restituisce l'isola 240x240 su nero puro (array RGB uint8)."""
    rgb = np.array(Image.open(path).convert("RGB"))
    mask = island_mask(rgb)
    clean = (rgb.astype(np.float32) * mask[..., None]).astype(np.uint8)

    ys, xs = np.nonzero(mask > 0.5)
    x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
    side = int(max(x1 - x0, y1 - y0) / FILL)
    cx, cy = (x0 + x1) // 2, (y0 + y1) // 2
    square = np.zeros((side, side, 3), np.uint8)
    # Copia con clipping: il quadrato può uscire dall'immagine originale
    sx0, sy0 = cx - side // 2, cy - side // 2
    src = clean[max(sy0, 0):sy0 + side, max(sx0, 0):sx0 + side]
    square[max(-sy0, 0):max(-sy0, 0) + src.shape[0], max(-sx0, 0):max(-sx0, 0) + src.shape[1]] = src

    out = cv2.resize(square, (SIZE, SIZE), interpolation=cv2.INTER_AREA)
    # Nitidezza leggera: sul display da 1,3" i dettagli acquerellati si impastano
    blur = cv2.GaussianBlur(out, (0, 0), 1.0)
    out = cv2.addWeighted(out, 1.35, blur, -0.35, 0)
    lum = out.mean(axis=2)
    out[lum < 10] = 0
    return out


class Fireflies:
    """Lucciole che salgono lente ondeggiando, con un loop perfetto."""

    def __init__(self, n, seed=3):
        rng = np.random.default_rng(seed)
        # Fasi distribuite in modo uniforme: sempre qualche lucciola visibile
        self.p = [dict(x=rng.uniform(25, 215), phase=i / n + rng.uniform(-0.03, 0.03),
                       sway=rng.uniform(4, 9), r=rng.choice([2.0, 2.6]),
                       tw=rng.uniform(0, 2 * math.pi)) for i in range(n)]

    def draw(self, img, t):
        """t in [0,1): ogni lucciola compie un tragitto intero per ciclo."""
        glow = np.zeros(img.shape[:2], np.float32)
        for f in self.p:
            k = (t + f["phase"]) % 1.0
            y = 230 - k * 220
            x = f["x"] + math.sin(2 * math.pi * (k * 2) + f["tw"]) * f["sway"]
            # Piena luminosità per quasi tutto il tragitto, dissolvenza solo agli estremi:
            # una lucciola fioca sul nero sembra una macchia di sporco, non luce.
            edge = min(k, 1 - k) / 0.12
            fade = min(1.0, edge)
            a = fade * (0.8 + 0.2 * math.sin(2 * math.pi * t * 3 + f["tw"]))
            if a < 0.35:
                continue
            c = (int(x * 4), int(y * 4))
            cv2.circle(glow, c, int(f["r"] * 4 * 2.2), a * 0.4, -1, cv2.LINE_AA, 2)   # alone
            cv2.circle(glow, c, int(f["r"] * 4), a, -1, cv2.LINE_AA, 2)              # nucleo
        glow = np.clip(glow, 0, 1)[..., None]
        color = np.array(GLOW, np.float32)
        # Nucleo quasi bianco, alone giallo: fusione "additiva" come una luce vera
        core = np.clip((glow - 0.7) / 0.3, 0, 1) * 60
        return np.clip(img.astype(np.float32) + glow * color + core, 0, 255).astype(np.uint8)


def animate(base, fireflies, bob):
    frames, durations = [], []
    flies = Fireflies(fireflies) if fireflies else None
    for i in range(LOOP_FRAMES):
        t = i / LOOP_FRAMES
        dy = int(round(BOB_PX * math.sin(2 * math.pi * t))) if bob else 0
        frame = np.zeros_like(base)
        if dy >= 0:
            frame[dy:] = base[:SIZE - dy]
        else:
            frame[:dy] = base[-dy:]
        if flies:
            frame = flies.draw(frame, t)
        # Senza particelle, i fotogrammi identici consecutivi si fondono in uno più lungo
        if not flies and frames and np.array_equal(frames[-1], frame):
            durations[-1] += FRAME_MS
            continue
        frames.append(frame)
        durations.append(FRAME_MS)
    return frames, durations


def save_gif(frames, durations, out):
    # Palette unica per tutti i fotogrammi: niente sfarfallio di colore e file più leggero
    # Al campione si aggiunge una sfumatura nero→giallo: senza, i pochi pixel delle
    # lucciole verrebbero arrotondati a colori scuri dell'isola.
    sample = np.concatenate(frames[:: max(1, len(frames) // 6)], axis=0)
    ramp = np.linspace(0, 1, SIZE)[None, :, None] * np.array(GLOW)[None, None, :]
    ramp = np.repeat(ramp, 60, axis=0).astype(np.uint8)
    strip = Image.fromarray(np.concatenate([sample, ramp], axis=0))
    palette = strip.quantize(colors=GIF_COLORS, method=Image.Quantize.MEDIANCUT)
    pal_frames = [Image.fromarray(f).quantize(palette=palette, dither=Image.Dither.NONE)
                  for f in frames]
    pal_frames[0].save(out, save_all=True, append_images=pal_frames[1:], duration=durations,
                       loop=0, optimize=True, disposal=1)  # optimize: salva solo le zone che cambiano


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("input")
    ap.add_argument("--out-prefix", required=True)
    ap.add_argument("--fireflies", type=int, default=0, help="numero di lucciole (0 = nessuna)")
    ap.add_argument("--bob", action="store_true", help="isola che ondeggia (file ~3 volte più pesante)")
    args = ap.parse_args()

    base = prepare(args.input)
    # JPG statico per l'album: baseline (il decoder del cubo non legge i progressive)
    Image.fromarray(base).save(args.out_prefix + ".jpg", quality=88, progressive=False,
                               optimize=True, subsampling=0)
    frames, durations = animate(base, args.fireflies, args.bob)
    suffix = ("-fluttua" if args.bob else "") + ("-lucciole" if args.fireflies else "")
    if not suffix:
        raise SystemExit("Specifica --fireflies N e/o --bob")
    save_gif(frames, durations, args.out_prefix + suffix + ".gif")
