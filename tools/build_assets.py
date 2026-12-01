"""Gera src/panel_gz.h (painel compactado, vai no programa) e a pasta data/ com os GIFs (memória de arquivos).

Uso: python3 tools/build_assets.py
Depois: pio run -t buildfs. Os GIFs originais ficam em assets/mons/<nome>.gif; o tipo de cada um está em DEFAULTS.
"""
import gzip, io, pathlib
from PIL import Image, ImageSequence

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULTS = [("aipom", "NOR"), ("elekid", "ELE"), ("spoink", "PSI"), ("phantump", "FAN")]
SIZE = 64
MAX_FRAMES = 30


def to_clock_gif(path: pathlib.Path) -> bytes:
    im = Image.open(path)
    frames, durs = [], []
    for f in ImageSequence.Iterator(im):
        frames.append(f.convert("RGBA"))
        durs.append(f.info.get("duration", im.info.get("duration", 60)) or 60)
    step = -(-len(frames) // MAX_FRAMES)
    frames = frames[::step]
    durs = [sum(durs[i:i + step]) for i in range(0, len(durs), step)][: len(frames)]
    box = None
    for f in frames:
        b = f.getchannel("A").point(lambda a: 255 if a > 40 else 0).getbbox()
        if b:
            box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    pixel_art = max(box[2] - box[0], box[3] - box[1]) <= 96 or path.stem == "spoink"
    out = []
    for f in frames:
        c = f.crop(box)
        sc = SIZE / max(c.size)
        c = c.resize((max(1, round(c.width * sc)), max(1, round(c.height * sc))),
                     Image.NEAREST if pixel_art else Image.LANCZOS)
        bg = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 255))
        bg.alpha_composite(c, ((SIZE - c.width) // 2, SIZE - c.height))
        out.append(bg.convert("RGB").quantize(64, dither=Image.Dither.NONE))
    buf = io.BytesIO()
    out[0].save(buf, "GIF", save_all=True, append_images=out[1:], duration=durs, loop=0, disposal=1, optimize=False)
    return buf.getvalue()


def main():
    """Monta a pasta data/, que vira a imagem da memória de arquivos (pio run -t buildfs)."""
    data = ROOT / "data"
    (data / "m").mkdir(parents=True, exist_ok=True)
    html = gzip.compress((ROOT / "src/panel.html").read_bytes(), 9)
    old = data / "panel.html.gz"
    if old.exists():
        old.unlink()
    rows = ",\n".join(", ".join(f"0x{b:02x}" for b in html[i:i + 20]) for i in range(0, len(html), 20))
    (ROOT / "src/panel_gz.h").write_text(
        "// Gerado por tools/build_assets.py a partir de src/panel.html. Não edite aqui.\n#pragma once\n#include <Arduino.h>\n"
        f"static const uint8_t PANEL_GZ[] PROGMEM = {{\n{rows}\n}};\nstatic const size_t PANEL_GZ_LEN = {len(html)};\n",
        encoding="utf-8")
    mons = []
    for name, typ in DEFAULTS:
        gif = to_clock_gif(ROOT / "assets/mons" / f"{name}.gif")
        (data / "m" / f"{name}.gif").write_bytes(gif)
        mons.append({"id": name, "type": typ, "lv": 1, "xp": 0})
        print(f"{name}: {len(gif)} bytes")
    import json
    (data / "mons.json").write_text(json.dumps(mons), encoding="utf-8")
    (data / "team.txt").write_text(",".join(n for n, _ in DEFAULTS), encoding="utf-8")
    print(f"painel compactado: {len(html)} bytes")


if __name__ == "__main__":
    main()
