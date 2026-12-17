"""
make_page.py — Crea simulator/index.html (pagina unica, senza dipendenze esterne):
incorpora il modulo WebAssembly del firmware e le immagini di media/.

Uso (dalla radice del repository):
    ./simulator/build.sh && python3 simulator/make_page.py
"""
import base64
import json
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def data_uri(path):
    mime = "image/gif" if path.lower().endswith(".gif") else "image/jpeg"
    with open(path, "rb") as f:
        return f"data:{mime};base64," + base64.b64encode(f.read()).decode()


def items(folder):
    d = os.path.join(ROOT, "media", folder)
    names = sorted(n for n in os.listdir(d) if n.lower().endswith((".jpg", ".jpeg", ".gif")))
    # Stesso ordine del cubo (alfabetico): gli indici del Player coincidono
    return [{"name": os.path.splitext(n)[0], "data": data_uri(os.path.join(d, n))} for n in names]


if __name__ == "__main__":
    with open(os.path.join(ROOT, "simulator", "template.html"), encoding="utf-8") as f:
        page = f.read()
    with open(os.path.join(ROOT, "simulator", "cubo.wasm"), "rb") as f:
        wasm = base64.b64encode(f.read()).decode()
    page = (page.replace("%%WASM%%", wasm)
                .replace("%%SCENES%%", json.dumps(items("scene")))
                .replace("%%SCRITTE%%", json.dumps(items("scritte"))))
    out = os.path.join(ROOT, "simulator", "index.html")
    with open(out, "w", encoding="utf-8") as f:
        f.write(page)
    print(f"{out}: {len(page) / 1024:.0f} KB")
