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


def blockout():
    """32x32 dev texture for blockout shapes: two muted checker tones in 1 m squares (the
    texture spans one 2 m tile) with a dark grid line, plus a faint quarter line."""
    light, dark = (150, 130, 100, 255), (124, 106, 82, 255)
    line, quarter = (70, 58, 46, 255), (138, 118, 90, 255)
    px = []
    for y in range(SIZE):
        for x in range(SIZE):
            if x % 16 == 0 or y % 16 == 0:
                px.append(line)
            elif x % 8 == 0 or y % 8 == 0:
                px.append(quarter)
            else:
                px.append(light if (x // 16 + y // 16) % 2 == 0 else dark)
    return px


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


def grass():
    """32x32 tiling grass: speckled greens with a few darker tufts (terrain tints it)."""
    rng = random.Random(21)
    greens = [(70, 104, 46, 255), (84, 122, 52, 255), (98, 138, 58, 255), (116, 152, 66, 255)]
    px = [pick(greens, 0.35 + rng.random() * 0.45) for _ in range(SIZE * SIZE)]
    for _ in range(40):  # tufts: short vertical strokes
        x, y = rng.randrange(SIZE), rng.randrange(SIZE)
        for k in range(rng.randrange(2, 4)):
            px[((y - k) % SIZE) * SIZE + x] = greens[0] if k == 0 else greens[3]
    return px


def ground():
    """32x32 tiling neutral ground: grey speckle, pebbles and tufts. Colour comes from the
    biome tints, so snow, rock, mud and grass all read true."""
    rng = random.Random(23)
    greys = [(118, 116, 110, 255), (138, 136, 130, 255), (156, 154, 148, 255), (176, 174, 168, 255)]
    px = [pick(greys, 0.3 + rng.random() * 0.5) for _ in range(SIZE * SIZE)]
    for _ in range(30):  # tufts and pebbles
        x, y = rng.randrange(SIZE), rng.randrange(SIZE)
        for k in range(rng.randrange(1, 3)):
            px[((y - k) % SIZE) * SIZE + x] = greys[0] if k == 0 else greys[3]
    return px


def tree():
    """32x64 pine: layered triangular boughs on a short trunk, transparent around it."""
    rng = random.Random(31)
    needles = [(22, 58, 30), (30, 74, 36), (40, 92, 44), (58, 112, 54)]
    bark = [(70, 46, 30), (88, 58, 36)]
    w, h = 32, 64
    px = [CLEAR] * (w * h)
    for y in range(52, 64):  # trunk
        for x in range(14, 18):
            px[y * w + x] = (*bark[(x + y) % 2], 255)
    for tier, (top, bottom, half) in enumerate(((2, 22, 8), (12, 36, 11), (24, 54, 15))):
        for y in range(top, bottom):
            t = (y - top) / (bottom - top)
            span = 1 + half * t
            for x in range(w):
                dx = x - 15.5
                if abs(dx) <= span - rng.random() * 1.2:
                    light = 0.35 + 0.4 * (1 - t) + (0.2 if dx < 0 else -0.1) + rng.random() * 0.15
                    px[y * w + x] = (*pick(needles, light), 255)
    return px, w, h


def rock():
    """32x24 grey boulder."""
    rng = random.Random(41)
    greys = [(70, 70, 74), (92, 92, 96), (112, 110, 112), (136, 134, 132)]
    w, h = 32, 24
    px = [CLEAR] * (w * h)
    for y in range(h):
        for x in range(w):
            dx, dy = (x - 15.5) / 15.0, (y - 23.0) / 20.0
            if dx * dx + dy * dy <= 1.0 - rng.random() * 0.08:
                light = 0.75 - (y / h) * 0.3 + (0.15 if dx < 0 else -0.15) + rng.random() * 0.15
                px[y * w + x] = (*pick(greys, light), 255)
    return px, w, h


def stairs_up():
    """32x32 stone stairway leading up toward daylight (dungeon exit)."""
    px = []
    for y in range(SIZE):
        for x in range(SIZE):
            if x < 3 or x > 28:
                px.append((60, 58, 62, 255))  # frame
            elif y < 10:
                g = 200 + (10 - y) * 5
                px.append((min(g, 255), min(g, 255), 200, 255))  # daylight
            else:
                step = (y - 10) // 4
                edge = (y - 10) % 4 == 0
                g = 120 - step * 14 - (20 if edge else 0)
                px.append((g, g - 4, g - 10, 255))
    return px, SIZE, SIZE


class Canvas:
    """Transparent RGBA canvas with 1-pixel plotting, thick lines and rectangles."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [CLEAR] * (w * h)

    def set(self, x, y, c):
        x, y = int(round(x)), int(round(y))
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = (*c[:3], 255)

    def line(self, x0, y0, x1, y1, c, width=1, shade=None):
        """`shade` (a palette) darkens across the stroke: light edge top-left, dark bottom-right."""
        n = max(1, int(max(abs(x1 - x0), abs(y1 - y0)) * 2))
        for i in range(n + 1):
            x, y = x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n
            for k in range(width):
                off = k - (width - 1) / 2
                col = c if shade is None else pick(shade, 1 - k / max(1, width - 1))
                self.set(x + off * 0.7, y - off * 0.7, col)

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.set(x, y, c)

    def poly(self, pts, color):
        """Fill a polygon (even-odd); color(x, y) picks each pixel's colour."""
        for y in range(self.h):
            for x in range(self.w):
                px, py, inside = x + 0.5, y + 0.5, False
                for (x0, y0), (x1, y1) in zip(pts, pts[1:] + pts[:1]):
                    if (y0 > py) != (y1 > py) and px < x0 + (py - y0) * (x1 - x0) / (y1 - y0):
                        inside = not inside
                if inside:
                    self.set(x, y, color(x, y))

    def box(self, centre, axis, half_u, half_v, color):
        """Fill a rotated rectangle; color(u, v) gets the pixel's coordinates in the box frame."""
        ux, uy = axis
        vx, vy = -uy, ux
        for y in range(self.h):
            for x in range(self.w):
                dx, dy = x + 0.5 - centre[0], y + 0.5 - centre[1]
                u, v = dx * ux + dy * uy, dx * vx + dy * vy
                if abs(u) <= half_u and abs(v) <= half_v:
                    self.set(x, y, color(u, v))

    def outline(self, c=(16, 12, 10)):
        """1-pixel dark outline around opaque pixels (reads well at low resolution)."""
        src = list(self.px)
        for y in range(self.h):
            for x in range(self.w):
                if src[y * self.w + x][3]:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < self.w and 0 <= ny < self.h and src[ny * self.w + nx][3] and src[ny * self.w + nx][:3] != c:
                        self.px[y * self.w + x] = (*c, 255)
                        break
        return self.px, self.w, self.h


STEEL = [(84, 88, 98), (136, 140, 150), (186, 190, 198), (226, 228, 232)]
WOOD = [(70, 44, 26), (98, 64, 38), (124, 84, 50)]
LEATHER = [(56, 34, 24), (84, 52, 34)]
BRASS = [(140, 104, 40), (196, 156, 64)]


# Weapons: 32x32, handle at the bottom right, pointing up-left (held in the right hand).
def sword():
    cv = Canvas(32, 32)
    cv.line(27, 28, 24, 25, LEATHER[1], 3)            # grip
    cv.line(29, 30, 29, 30, BRASS[1], 2)              # pommel
    cv.line(19, 26, 26, 19, BRASS[1], 2)              # crossguard
    cv.line(22, 22, 5, 5, None, 4, STEEL[1:])         # blade
    cv.line(21, 21, 6, 6, STEEL[3])                   # edge highlight
    cv.set(4, 4, STEEL[3])
    return cv.outline()


def dagger():
    cv = Canvas(32, 32)
    cv.line(27, 28, 24, 25, LEATHER[1], 3)
    cv.line(21, 26, 26, 21, BRASS[0], 2)
    cv.line(22, 22, 13, 13, None, 3, STEEL[1:])
    cv.line(21, 21, 14, 14, STEEL[3])
    cv.set(12, 12, STEEL[2])
    return cv.outline()


def axe():
    cv = Canvas(32, 32)
    cv.line(28, 29, 8, 9, None, 3, WOOD)              # haft
    blade = [(8, 8), (12, 5), (15, 2), (19, 0), (24, 2), (25, 7), (23, 12), (19, 14), (14, 13), (11, 12)]
    cv.poly(blade, lambda x, y: pick(STEEL, 0.6 - (y - x * 0.4) / 24))
    cv.line(19, 0, 25, 7, STEEL[3], 1)                # honed edge
    cv.line(24, 2, 23, 12, STEEL[3], 1)
    cv.poly([(8, 8), (5, 9), (4, 13), (8, 12)], lambda x, y: STEEL[1])   # back spike
    return cv.outline()


def hammer():
    cv = Canvas(32, 32)
    cv.line(28, 29, 11, 12, None, 3, WOOD)
    cv.line(27, 28, 24, 25, LEATHER[1], 3)
    # Heavy block head across the haft's end: long axis (1, -1), short axis along the haft.
    cv.box((10.5, 10.5), (0.7071, -0.7071), 8.5, 4.0, lambda u, v: pick(STEEL, 0.75 - v / 10 - u / 30))
    cv.box((10.5, 10.5), (0.7071, -0.7071), 1.2, 4.2, lambda u, v: STEEL[0])  # iron band
    return cv.outline()


def bow():
    cv = Canvas(32, 32)
    pts = []
    for i in range(25):                               # limb arc from top-left to bottom-right, bowed outward
        t = i / 24
        x, y = 4 + 24 * t, 4 + 24 * t
        bulge = 7 * (1 - (2 * t - 1) ** 2)
        pts.append((x + bulge, y - bulge))
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        cv.line(x0, y0, x1, y1, None, 3, WOOD)
    cv.line(4, 4, 28, 28, (214, 206, 180))            # string
    cv.line(17, 13, 21, 17, LEATHER[1], 3)            # grip wrap
    return cv.outline()


def arrow():
    """16x16 arrow in flight, pointing up-left."""
    cv = Canvas(16, 16)
    cv.line(13, 13, 3, 3, WOOD[2], 1)
    cv.line(2, 2, 4, 2, STEEL[2]); cv.line(2, 2, 2, 4, STEEL[2]); cv.set(3, 3, STEEL[3])
    for k in range(3):
        cv.set(12 + k, 11 + k, (220, 220, 210)); cv.set(11 + k, 12 + k, (190, 60, 50))
    return cv.outline()


def quiver():
    """16x24 leather quiver full of fletched arrows (arrow pickup)."""
    cv = Canvas(16, 24)
    cv.rect(4, 9, 11, 22, LEATHER[0]); cv.rect(5, 9, 10, 21, LEATHER[1]); cv.rect(4, 12, 11, 13, BRASS[0])
    for i, x in enumerate((5, 7, 9, 11)):
        cv.line(x, 9, x - 1 + i % 2, 2, WOOD[2])
        cv.set(x - 1 + i % 2, 1, (220, 220, 210)); cv.set(x - 1 + i % 2, 2, (190, 60, 50))
    return cv.outline()


def potion():
    """16x16 round red flask."""
    cv = Canvas(16, 16)
    for y in range(16):
        for x in range(16):
            dx, dy = (x - 7.5) / 5.5, (y - 10) / 5
            if dx * dx + dy * dy <= 1:
                cv.set(x, y, pick([(110, 16, 24), (170, 30, 36), (220, 60, 60)], 0.9 - (dx + dy) * 0.35 - 0.2))
    cv.rect(6, 2, 9, 5, (170, 190, 200)); cv.rect(6, 1, 9, 1, WOOD[1])
    cv.set(5, 8, (255, 200, 200))
    return cv.outline()


def merchant():
    """32x64 hooded merchant with a lantern, 2 frames (breathing) side by side: 64x64."""
    w, h = 64, 64
    cv = Canvas(w, h)
    cloak = [(40, 36, 52), (58, 52, 74), (78, 70, 96)]
    for f in range(2):
        ox, rise = f * 32, f
        for y in range(18 + rise, 63):                # robe widening to the ground
            half = 6 + (y - 18) * 0.22
            for x in range(32):
                dx = x - 15.5
                if abs(dx) <= half:
                    cv.set(ox + x, y, pick(cloak, 0.65 - dx / (half * 3) - (y - 18) / 140))
        for y in range(8 + rise, 22 + rise):          # hood
            for x in range(32):
                dx, dy = (x - 15.5) / 7, (y - 15 - rise) / 7.5
                if dx * dx + dy * dy <= 1:
                    cv.set(ox + x, y, pick(cloak, 0.7 - dx * 0.3))
        cv.rect(ox + 12, 13 + rise, ox + 19, 19 + rise, (22, 18, 20))   # shadowed face
        cv.set(ox + 14, 15 + rise, (230, 200, 120)); cv.set(ox + 17, 15 + rise, (230, 200, 120))
        cv.rect(ox + 13, 21 + rise, ox + 18, 26 + rise, (150, 140, 120))  # beard
        cv.rect(ox + 23, 34, ox + 26, 39, BRASS[1])                     # lantern
        cv.rect(ox + 24, 35, ox + 25, 38, (255, 214, 120))
        cv.line(ox + 24, 33, ox + 22, 29, BRASS[0])
    return cv.outline()


def ellipse(cv, cx, cy, rx, ry, color_fn):
    for y in range(int(cy - ry) - 1, int(cy + ry) + 2):
        for x in range(int(cx - rx) - 1, int(cx + rx) + 2):
            dx, dy = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
            if dx * dx + dy * dy <= 1.0:
                cv.set(x, y, color_fn(dx, dy))


def frames(gen, count, w, h):
    """Run gen(cv, ox, frame) for each frame into one horizontal strip."""
    cv = Canvas(w * count, h)
    for f in range(count):
        gen(cv, f * w, f)
    return cv.outline()


def person(cloak, skin=(196, 160, 130), beard=None, hood=True, hat=None, staff=None, glow=None):
    """32x64 robed townsfolk, 2 frames (breathing) side by side: 64x64."""
    def draw(cv, ox, f):
        rise = f
        for y in range(20 + rise, 63):                            # robe widening to the ground
            half = 6 + (y - 20) * 0.2
            for x in range(32):
                dx = x - 15.5
                if abs(dx) <= half:
                    cv.set(ox + x, y, pick(cloak, 0.65 - dx / (half * 3) - (y - 20) / 140))
        ellipse(cv, ox + 16, 15 + rise, 4.5, 5, lambda dx, dy: pick([shade_rgb(skin, 0.7), skin], 0.8 - dx * 0.4))  # face
        cv.set(ox + 14, 14 + rise, (30, 24, 20)); cv.set(ox + 17, 14 + rise, (30, 24, 20))
        if glow:
            cv.set(ox + 14, 14 + rise, glow); cv.set(ox + 17, 14 + rise, glow)
        if hood:
            for y in range(7 + rise, 22 + rise):
                for x in range(32):
                    dx, dy = (x - 15.5) / 7.5, (y - 15 - rise) / 8
                    if dx * dx + dy * dy <= 1 and not (abs(x - 15.5) < 4.5 and 10 + rise < y < 21 + rise):
                        cv.set(ox + x, y, pick(cloak, 0.75 - dx * 0.3))
        if hat:                                                     # pointed hat with a brim
            cv.poly([(ox + 9, 10 + rise), (ox + 23, 10 + rise), (ox + 18, -1 + rise), (ox + 15, 1 + rise)], lambda x, y: hat)
            cv.rect(ox + 6, 10 + rise, ox + 25, 11 + rise, shade_rgb(hat, 0.8))
        if beard:
            cv.poly([(ox + 12, 18 + rise), (ox + 20, 18 + rise), (ox + 16, 30 + rise)], lambda x, y: beard)
        if staff:
            cv.line(ox + 26, 62, ox + 26, 8 + rise, staff, 2)
            cv.rect(ox + 25, 6 + rise, ox + 28, 9 + rise, (120, 200, 255) if glow else staff)
    return frames(draw, 2, 32, 64)


def shade_rgb(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def elder():
    return person([(70, 70, 82), (110, 110, 124), (150, 150, 164)], beard=(226, 226, 220), hood=False,
                  staff=(104, 76, 48))


def hermit():
    return person([(52, 60, 36), (78, 88, 52), (104, 112, 70)], skin=(176, 140, 110), beard=(130, 120, 100),
                  staff=(84, 62, 40))


def witch():
    return person([(36, 30, 44), (58, 46, 70), (80, 64, 96)], skin=(150, 170, 130), hood=False, hat=(40, 32, 52))


def ghost():
    return person([(90, 120, 140), (130, 170, 190), (180, 214, 230)], skin=(200, 226, 236), beard=(210, 236, 246),
                  hood=False, glow=(160, 255, 255))


# Monsters (front-facing: they come at you), 2-frame strips.
def wolf():
    fur = [(52, 52, 58), (84, 84, 92), (118, 116, 122), (150, 148, 150)]

    def draw(cv, ox, f):
        step = 1 if f else -1
        for side, lx in ((-1, 10), (1, 21)):                       # legs, alternating stride
            lift = 1 if side == step else 0
            cv.rect(ox + lx, 23 - lift, ox + lx + 2, 30 - lift, fur[0])
        ellipse(cv, ox + 16, 20, 10, 6, lambda dx, dy: pick(fur, 0.75 - dy * 0.3 - abs(dx) * 0.3))  # body
        ellipse(cv, ox + 16, 13, 6.5, 5.5, lambda dx, dy: pick(fur, 0.8 - dy * 0.35))  # head
        for ex in (10, 19):                                         # ears
            cv.poly([(ox + ex, 9), (ox + ex + 3, 9), (ox + ex + 1.5, 3)], lambda x, y: fur[1])
        ellipse(cv, ox + 16, 16.5, 3, 2.2, lambda dx, dy: fur[3])  # muzzle
        cv.rect(ox + 15, 15, ox + 16, 16, (20, 16, 16))            # nose
        cv.set(ox + 13, 12, (255, 210, 60)); cv.set(ox + 18, 12, (255, 210, 60))  # eyes
        cv.rect(ox + 14, 18, ox + 17, 18, (220, 220, 210))          # teeth
    return frames(draw, 2, 32, 32)


def skeleton():
    bone, dark = [(150, 142, 120), (196, 188, 164), (226, 220, 200)], (40, 34, 30)

    def draw(cv, ox, f):
        sway = 1 if f else -1
        ellipse(cv, ox + 16, 9, 5, 5.5, lambda dx, dy: pick(bone, 0.8 - dy * 0.3 - dx * 0.2))  # skull
        cv.rect(ox + 13, 8, ox + 14, 9, dark); cv.rect(ox + 17, 8, ox + 18, 9, dark)           # sockets
        cv.set(ox + 13, 8, (255, 90, 40)); cv.set(ox + 18, 8, (255, 90, 40))
        cv.rect(ox + 14, 13, ox + 17, 14, bone[1])                                              # jaw
        cv.rect(ox + 15, 15, ox + 16, 40, bone[1])                                               # spine
        for i in range(5):                                                                     # ribs
            cv.line(ox + 10, 19 + i * 3, ox + 21, 19 + i * 3, bone[2 - i % 2])
        cv.line(ox + 9, 17, ox + 22, 17, bone[2])                                                # collarbone
        cv.line(ox + 9, 17, ox + 6 + sway, 30, bone[1], 2); cv.line(ox + 6 + sway, 30, ox + 7 + sway, 40, bone[0], 2)
        cv.line(ox + 22, 17, ox + 25 - sway, 30, bone[1], 2); cv.line(ox + 25 - sway, 30, ox + 24 - sway, 40, bone[0], 2)
        cv.line(ox + 26 - sway, 41, ox + 29 - sway, 22, (120, 120, 128), 2)                    # rusty blade
        cv.rect(ox + 11, 40, ox + 20, 43, bone[1])                                               # pelvis
        cv.line(ox + 12, 44, ox + 11 + sway, 62, bone[1], 2); cv.line(ox + 19, 44, ox + 20 - sway, 62, bone[1], 2)
    return frames(draw, 2, 32, 64)


def wraith():
    robe = [(20, 16, 30), (40, 32, 58), (64, 52, 88)]

    def draw(cv, ox, f):
        for y in range(6, 47):                                      # robe, widening, tattered hem
            half = 5 + (y - 6) * 0.22
            for x in range(32):
                dx = x - 15.5
                hem = y > 38 and ((x + f * 2) % 5 < 2) and y > 42 - (x % 3)
                if abs(dx) <= half and not hem:
                    cv.set(ox + x, y, pick(robe, 0.7 - dx / (half * 2.5) - (y - 6) / 120))
        ellipse(cv, ox + 16, 12, 5, 5, lambda dx, dy: (8, 6, 12))   # void under the hood
        cv.rect(ox + 13, 11, ox + 14, 12, (120, 240, 255)); cv.rect(ox + 17, 11, ox + 18, 12, (120, 240, 255))
        for side in (-1, 1):                                        # reaching claws
            x0 = 16 + side * (9 + f)
            cv.line(ox + x0, 22, ox + x0 + side * 3, 30, (190, 200, 210))
            cv.line(ox + x0 + side * 3, 30, ox + x0 + side * 2, 33, (190, 200, 210))
    return frames(draw, 2, 32, 48)


# Biome props.
def dead_tree():
    cv = Canvas(32, 64)
    bark = [(46, 38, 34), (70, 58, 50), (92, 80, 70)]
    cv.line(16, 63, 15, 20, None, 4, bark)
    for (x0, y0, x1, y1) in ((15, 34, 5, 22), (16, 28, 27, 16), (15, 22, 9, 8), (15, 22, 20, 4), (8, 26, 2, 20),
                             (24, 20, 29, 12), (12, 14, 8, 10), (20, 10, 24, 6)):
        cv.line(x0, y0, x1, y1, None, 2, bark)
    return cv.outline()


def reeds():
    cv = Canvas(32, 24)
    rng = random.Random(61)
    for i in range(14):
        x = 3 + i * 2 + rng.random()
        top = 4 + rng.random() * 10
        lean = (rng.random() - 0.5) * 6
        cv.line(x, 23, x + lean, top, pick([(70, 86, 40), (96, 108, 52), (124, 120, 64)], rng.random()))
        if i % 4 == 1:
            cv.rect(int(x + lean) - 1, int(top) - 1, int(x + lean), int(top) + 3, (86, 54, 30))  # cattail
    return cv.outline()


def grave():
    cv = Canvas(16, 24)
    stone = [(70, 70, 76), (98, 98, 104), (124, 122, 126)]
    for y in range(3, 24):
        for x in range(2, 14):
            dx, dy = (x - 7.5) / 5.5, (y - 8) / 5.5
            if y >= 8 or dx * dx + dy * dy <= 1:
                moss = random.Random(x * 31 + y).random() < 0.12 + y / 80
                cv.set(x, y, (64, 82, 52) if moss else pick(stone, 0.75 - (x - 2) / 20 - y / 60))
    cv.rect(7, 7, 8, 15, (52, 52, 58)); cv.rect(5, 9, 10, 10, (52, 52, 58))     # carved cross
    return cv.outline()


def pillar():
    cv = Canvas(24, 48)
    stone = [(118, 112, 100), (150, 144, 130), (176, 170, 156)]
    cv.rect(2, 42, 21, 47, stone[0]); cv.rect(3, 40, 20, 41, stone[1])           # plinth
    for y in range(10, 40):
        for x in range(5, 19):
            if y < 14 and x > 5 + (14 - y) * 1.6:                                 # broken top
                continue
            fl = (x - 5) % 4 == 0
            cv.set(x, y, stone[0] if fl else pick(stone, 0.85 - (x - 5) / 18))
    return cv.outline()


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "game/sandbox/assets/textures"
    for name, gen in (("sword", sword), ("dagger", dagger), ("axe", axe), ("hammer", hammer), ("bow", bow),
                      ("arrow", arrow), ("quiver", quiver), ("potion", potion), ("merchant", merchant),
                      ("wolf", wolf), ("skeleton", skeleton), ("wraith", wraith), ("dead_tree", dead_tree),
                      ("reeds", reeds), ("grave", grave), ("pillar", pillar), ("elder", elder), ("hermit", hermit),
                      ("witch", witch), ("ghost", ghost)):
        pixels, w, h = gen()
        write_png(out / f"{name}.png", pixels, w, h)
        print("wrote", out / f"{name}.png")
    write_png(out / "grass.png", grass(), SIZE, SIZE)
    write_png(out / "ground.png", ground(), SIZE, SIZE)
    for name, gen in (("tree", tree), ("rock", rock), ("stairs_up", stairs_up)):
        pixels, w, h = gen()
        write_png(out / f"{name}.png", pixels, w, h)
        print("wrote", out / f"{name}.png")
    out.mkdir(parents=True, exist_ok=True)
    for name, gen in (("brick", brick), ("flagstone", flagstone), ("planks", planks), ("blockout", blockout)):
        write_png(out / f"{name}.png", gen(), SIZE, SIZE)
        print("wrote", out / f"{name}.png")
    for name, gen in (("torch", torch_sheet), ("barrel", barrel), ("gem", gem_sheet)):
        pixels, w, h = gen()
        write_png(out / f"{name}.png", pixels, w, h)
        print("wrote", out / f"{name}.png")


if __name__ == "__main__":
    main()
