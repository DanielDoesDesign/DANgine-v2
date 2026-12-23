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


CLEAR = (0, 0, 0, 0)


def torch_sheet():
    """4 frames of 16x32: iron cup on a wooden pole, flickering flame. 64x32."""
    rng = random.Random(4)
    fw, h = 16, 32
    flame = [(255, 250, 200, 255), (255, 214, 90, 255), (246, 140, 40, 255), (196, 62, 24, 255)]
    px = [CLEAR] * (fw * 4 * h)
    for f in range(4):
        sway = (-1, 0, 1, 0)[f]
        tall = (10, 11, 9, 11)[f]
        for y in range(h):
            for x in range(fw):
                c = CLEAR
                if 15 <= y and 7 <= x <= 8:
                    c = (92, 60, 34, 255) if x == 7 else (70, 44, 26, 255)
                elif 12 <= y <= 14 and 4 <= x <= 11:
                    c = (80, 80, 88, 255) if y == 12 else (52, 52, 60, 255)
                elif y < 12:
                    cy = 12 - y  # height above the cup
                    if cy <= tall:
                        half = 4.2 * (1 - (cy / tall) ** 1.6)
                        dx = x - 7.5 - sway * cy / tall
                        if abs(dx) <= half + rng.random() * 0.6:
                            t = abs(dx) / max(half, 0.5) * 0.6 + cy / tall * 0.5
                            c = pick(flame, t)
                px[y * fw * 4 + f * fw + x] = c
    return px, fw * 4, h


def barrel():
    """32x32 wooden barrel with iron bands, transparent around it."""
    rng = random.Random(5)
    wood = [(70, 42, 22, 255), (96, 60, 32, 255), (120, 78, 42, 255), (138, 92, 52, 255)]
    px = []
    for y in range(32):
        for x in range(32):
            bulge = 1.5 * (1 - ((y - 17) / 15) ** 2)
            left, right = 6 - bulge, 25 + bulge
            if y < 3 or x < left or x > right:
                px.append(CLEAR)
                continue
            u = (x - left) / (right - left)          # 0..1 across
            shade = 1 - abs(u - 0.45) * 1.4          # rounder in the middle
            if y in (8, 9, 25, 26):
                g = int(60 + 50 * shade)
                px.append((g, g, g + 8, 255))
            elif y <= 4:
                px.append(pick(wood, 0.9))           # lighter rim on top
            elif int((x - left) / 4) != int((x - left + 1) / 4):
                px.append(wood[0])                   # stave gaps
            else:
                px.append(pick(wood, shade * 0.9 + rng.random() * 0.15))
    return px, 32, 32


def gem_sheet():
    """4 frames of 16x16: a cut gem whose highlight sweeps across. 64x16."""
    blue = [(20, 40, 110, 255), (30, 90, 180, 255), (60, 160, 230, 255), (150, 230, 255, 255)]
    fw = 16
    px = [CLEAR] * (fw * 4 * fw)
    for f in range(4):
        hx = 4 + f * 2.5
        for y in range(fw):
            for x in range(fw):
                d = abs(x - 7.5) / 6.5 + abs(y - 7.5) / 7.5
                if d > 1.0:
                    continue
                t = 0.75 - d * 0.5 + (0.25 if y < 7 else -0.15)
                if abs(x - hx) + abs(y - 5) < 2.2:
                    t = 1.0
                px[y * fw * 4 + f * fw + x] = pick(blue, t)
    return px, fw * 4, fw


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "game/sandbox/assets/textures"
    out.mkdir(parents=True, exist_ok=True)
    for name, gen in (("brick", brick), ("flagstone", flagstone), ("planks", planks)):
        write_png(out / f"{name}.png", gen(), SIZE, SIZE)
        print("wrote", out / f"{name}.png")
    for name, gen in (("torch", torch_sheet), ("barrel", barrel), ("gem", gem_sheet)):
        pixels, w, h = gen()
        write_png(out / f"{name}.png", pixels, w, h)
        print("wrote", out / f"{name}.png")


if __name__ == "__main__":
    main()
