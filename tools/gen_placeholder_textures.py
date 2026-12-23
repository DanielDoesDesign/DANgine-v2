"""Generate the sandbox's placeholder textures (32x32 PNGs, limited palettes).

Python standard library only. Output is deterministic, so re-running it gives
byte-identical files. Usage:  python tools/gen_placeholder_textures.py [out_dir]
"""
import random
import struct
import sys
import zlib
from pathlib import Path

SIZE = 32


def write_png(path, pixels, w, h):
    raw = b"".join(b"\x00" + bytes(c for px in pixels[y * w:(y + 1) * w] for c in px) for y in range(h))

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    Path(path).write_bytes(png)


def pick(palette, t):
    return palette[max(0, min(len(palette) - 1, int(t * len(palette))))]


def brick():
    rng = random.Random(1)
    mortar = (58, 52, 48, 255)
    shades = [(96, 38, 30, 255), (118, 48, 36, 255), (136, 58, 42, 255), (152, 70, 50, 255)]
    px = []
    tint = {}
    for y in range(SIZE):
        row = y // 8
        for x in range(SIZE):
            off = 8 if row % 2 else 0
            bx = (x + off) % SIZE
            col = bx // 16
            if y % 8 == 7 or bx % 16 == 15:
                px.append(mortar)
                continue
            base = tint.setdefault((row, col), rng.random() * 0.6 + 0.2)
            px.append(pick(shades, base + (rng.random() - 0.5) * 0.35))
    return px


def flagstone():
    rng = random.Random(2)
    gap = (34, 34, 38, 255)
    stone = [(70, 72, 78, 255), (84, 86, 92, 255), (98, 98, 104, 255), (112, 110, 114, 255)]
    px = []
    tint = {}
    for y in range(SIZE):
        for x in range(SIZE):
            if x % 16 == 0 or y % 16 == 0:
                px.append(gap)
                continue
            base = tint.setdefault((x // 16, y // 16), rng.random() * 0.5 + 0.25)
            px.append(pick(stone, base + (rng.random() - 0.5) * 0.4))
    return px


def planks():
    rng = random.Random(3)
    seam = (40, 26, 16, 255)
    wood = [(78, 52, 30, 255), (92, 62, 36, 255), (106, 72, 42, 255), (120, 84, 50, 255)]
    px = []
    for y in range(SIZE):
        plank = y // 8
        for x in range(SIZE):
            if y % 8 == 0 or (x + plank * 11) % SIZE == 0:
                px.append(seam)
                continue
            grain = 0.5 + 0.25 * ((x * 3 + plank * 7 + (y % 8) * 13) % 5 - 2) / 2
            px.append(pick(wood, grain + (rng.random() - 0.5) * 0.2))
    return px


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "game/sandbox/assets/textures"
    out.mkdir(parents=True, exist_ok=True)
    for name, gen in (("brick", brick), ("flagstone", flagstone), ("planks", planks)):
        write_png(out / f"{name}.png", gen(), SIZE, SIZE)
        print("wrote", out / f"{name}.png")


if __name__ == "__main__":
    main()
