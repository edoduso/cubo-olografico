"""
gif2mono.py — Converte le GIF bianco/nero delle scritte nel formato .mono del cubo.

Perché: il decoder GIF sull'ESP8266 richiede ~24 KB di RAM in un unico blocco,
troppi con Wi-Fi e server web attivi. Le scritte sono solo bianco e nero: in
formato .mono (1 bit per pixel, compresso) il cubo le disegna con 7 KB e il
risultato è identico pixel per pixel alla GIF.

Formato .mono (little-endian):
  "HMO1"            4 byte  firma
  frames            uint8
  width, height     uint16, uint16   (240, 240)
  delay_ms          uint16           durata di ogni fotogramma
  per fotogramma:   uint16 lunghezza compressa + dati PackBits
  Bitmap: righe da ceil(w/8) byte, bit più significativo = pixel a sinistra, 1 = bianco.
  PackBits: n < 128 → copia n+1 byte letterali; n ≥ 128 → ripete il byte seguente 257-n volte.

Uso:
    python3 tools/gif2mono.py media/scritte/*.gif --out media/cubo/scritte
"""
import argparse
import os
import struct

from PIL import Image, ImageSequence


def packbits(data: bytes) -> bytes:
    out, i, n = bytearray(), 0, len(data)
    while i < n:
        # ripetizione?
        j = i + 1
        while j < n and j - i < 128 and data[j] == data[i]:
            j += 1
        if j - i >= 3:
            out += bytes([257 - (j - i), data[i]])
            i = j
            continue
        # sequenza letterale fino alla prossima ripetizione di almeno 3 byte
        j = i
        while j < n and j - i < 128:
            if j + 2 < n and data[j] == data[j + 1] == data[j + 2]:
                break
            j += 1
        out += bytes([j - i - 1]) + data[i:j]
        i = j
    return bytes(out)


def unpackbits(data: bytes, size: int) -> bytes:
    out, i = bytearray(), 0
    while len(out) < size:
        c = data[i]
        i += 1
        if c < 128:
            out += data[i:i + c + 1]
            i += c + 1
        else:
            out += bytes([data[i]]) * (257 - c)
            i += 1
    return bytes(out)


def convert(path: str, out_dir: str) -> str:
    im = Image.open(path)
    frames, delay = [], im.info.get("duration", 110)
    for fr in ImageSequence.Iterator(im):
        f = fr.convert("L").resize((240, 240)) if fr.size != (240, 240) else fr.convert("L")
        bw = f.point(lambda v: 255 if v > 127 else 0).convert("1")
        raw = bw.tobytes()                     # PIL "1": MSB = pixel a sinistra, 1 = bianco
        packed = packbits(raw)
        assert unpackbits(packed, len(raw)) == raw
        frames.append(packed)
    name = os.path.splitext(os.path.basename(path))[0] + ".mono"
    dst = os.path.join(out_dir, name)
    with open(dst, "wb") as f:
        f.write(b"HMO1" + struct.pack("<BHHH", len(frames), 240, 240, int(delay)))
        for p in frames:
            f.write(struct.pack("<H", len(p)) + p)
    return dst


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("gifs", nargs="+")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    for g in a.gifs:
        d = convert(g, a.out)
        print(f"{os.path.basename(d):28s} {os.path.getsize(d) / 1024:5.1f} KB")
