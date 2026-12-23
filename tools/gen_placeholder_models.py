"""Generate placeholder models in the format Blockbench exports (OBJ + MTL + PNG atlas).

Cuboids in model pixels (16 px = 1 block = 1 m here), each face mapped to a pixel-exact
region of a small texture atlas, exactly like Blockbench's per-face UV. Replace the output
with real Blockbench exports (File > Export > Export OBJ Model) at any time.
Python standard library only; deterministic.  Usage: python tools/gen_placeholder_models.py
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from gen_placeholder_textures import write_png  # noqa: E402

TEX_W, TEX_H = 64, 32


def chest_texture():
    rng = random.Random(7)
    wood = [(74, 44, 24), (92, 56, 30), (108, 68, 36), (124, 80, 44)]
    iron = (58, 58, 66)
    iron_hi = (96, 96, 108)
    gold = (226, 182, 60)
    px = [(0, 0, 0, 0)] * (TEX_W * TEX_H)

    def put(x, y, c):
        px[y * TEX_W + x] = (*c, 255)

    def planks(x0, y0, w, h, band_rows=()):
        for y in range(h):
            for x in range(w):
                edge = x in (0, w - 1) or y in (0, h - 1)
                if edge:
                    c = iron_hi if (x + y) % 5 == 0 else iron
                elif y in band_rows:
                    c = iron
                elif y % 3 == 0:
                    c = wood[0]  # plank seam
                else:
                    c = wood[1 + int(rng.random() * 3)]
                put(x0 + x, y0 + y, c)

    planks(0, 0, 14, 10)              # body side
    planks(0, 10, 14, 5, band_rows=(4,))  # lid side (band at the seam)
    planks(16, 0, 14, 14, band_rows=(6, 7))  # lid top
    planks(16, 14, 14, 14)            # bottom
    for y in range(4):                # lock plate
        for x in range(2):
            put(32 + x, y, gold if y != 3 else (160, 120, 30))
    return px


def slime_texture():
    rng = random.Random(11)
    greens = [(46, 120, 52), (62, 150, 60), (84, 178, 72), (120, 206, 98)]
    px = [(0, 0, 0, 0)] * (TEX_W * TEX_H)

    def put(x, y, c):
        px[y * TEX_W + x] = (*c, 255)

    def goo(x0, y0, w, h):
        for y in range(h):
            for x in range(w):
                t = 0.55 + 0.35 * (1 - y / h) + rng.random() * 0.2  # lighter on top
                c = greens[min(3, int(t * 3))]
                if x in (0, w - 1) or y == h - 1:
                    c = greens[0]
                put(x0 + x, y0 + y, c)

    goo(0, 0, 12, 10)    # side
    goo(16, 0, 12, 10)   # face
    for (ex, ey) in ((19, 3), (24, 3)):  # eyes: 2x2 dark with a highlight
        for dy in range(2):
            for dx in range(2):
                put(ex + dx, ey + dy, (16, 28, 18) if (dx, dy) != (0, 0) else (220, 255, 220))
    for x in range(20, 26):  # mouth
        put(x, 7, (24, 60, 28))
    goo(32, 0, 12, 12)   # top
    goo(48, 0, 12, 12)   # bottom
    return px


def cuboid(lines, state, x0, y0, z0, x1, y1, z1, uv):
    """Six faces of a box in model pixels; uv[face] = (px, py, w, h) region in the atlas."""
    s = 1 / 16
    faces = {
        "north": ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
        "south": ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        "east": ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
        "west": ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        "up": ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
        "down": ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
    }
    for name, (corners, n) in faces.items():
        px, py, w, h = uv[name]
        u0, u1 = px / TEX_W, (px + w) / TEX_W
        vb, vt = 1 - (py + h) / TEX_H, 1 - py / TEX_H  # OBJ v is up
        for (x, y, z) in corners:
            lines.append(f"v {(x - 8) * s:.6f} {y * s:.6f} {(z - 8) * s:.6f}")
        for (u, v) in ((u0, vb), (u1, vb), (u1, vt), (u0, vt)):
            lines.append(f"vt {u:.6f} {v:.6f}")
        lines.append(f"vn {n[0]} {n[1]} {n[2]}")
        b, nb = state["v"], state["n"]
        lines.append("f " + " ".join(f"{b + i}/{b + i}/{nb}" for i in range(1, 5)))
        state["v"] += 4
        state["n"] += 1


def tiled_cuboid(lines, state, name, material, box, center, tile=32):
    """A named cube (one `o` per cube, as Blockbench writes) whose faces repeat a `tile` px
    texture at 1 texel per model pixel. box = (x0, y0, z0, x1, y1, z1) in model pixels."""
    x0, y0, z0, x1, y1, z1 = box
    cx, cz = center
    s = 1 / 16
    lines.append(f"o {name}")
    lines.append(f"usemtl {material}")
    faces = [
        ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1), x1 - x0, y1 - y0),
        ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1), x1 - x0, y1 - y0),
        ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0), z1 - z0, y1 - y0),
        ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0), z1 - z0, y1 - y0),
        ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0), x1 - x0, z1 - z0),
        ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0), x1 - x0, z1 - z0),
    ]
    for corners, n, w, h in faces:
        for (x, y, z) in corners:
            lines.append(f"v {(x - cx) * s:.6f} {y * s:.6f} {(z - cz) * s:.6f}")
        for (u, v) in ((0, 0), (w / tile, 0), (w / tile, h / tile), (0, h / tile)):
            lines.append(f"vt {u:.6f} {v:.6f}")
        lines.append(f"vn {n[0]} {n[1]} {n[2]}")
        b, nb = state["v"], state["n"]
        lines.append("f " + " ".join(f"{b + i}/{b + i}/{nb}" for i in range(1, 5)))
        state["v"] += 4
        state["n"] += 1


def stone_texture(seed, palette, block_w=16, block_h=8):
    rng = random.Random(seed)
    px = []
    for y in range(32):
        row = y // block_h
        for x in range(32):
            off = (block_w // 2) if row % 2 else 0
            if y % block_h == 0 or (x + off) % block_w == 0:
                px.append((*palette[0], 255))
            else:
                px.append((*palette[1 + int(rng.random() * (len(palette) - 1))], 255))
    return px


def crypt(out):
    """A small stone crypt (7 x 7 m, doorway on the +Z side) that leads down to the dungeon."""
    write_png(out / "crypt_stone.png", stone_texture(51, [(58, 56, 54), (104, 100, 94), (118, 114, 106), (132, 126, 116)]), 32, 32)
    write_png(out / "crypt_roof.png", stone_texture(52, [(34, 36, 44), (62, 66, 78), (72, 76, 88)], 8, 4), 32, 32)
    write_png(out / "crypt_dark.png", stone_texture(53, [(10, 10, 12), (22, 20, 24), (28, 26, 30)]), 32, 32)
    lines = ["# Made in Blockbench (placeholder generated by tools/gen_placeholder_models.py)", "mtllib crypt.mtl"]
    state = {"v": 0, "n": 0}
    c = (56, 56)
    parts = [
        ("wall_back", "m_stone", (0, 0, 0, 112, 64, 8)),
        ("wall_left", "m_stone", (0, 0, 8, 8, 64, 112)),
        ("wall_right", "m_stone", (104, 0, 8, 112, 64, 112)),
        ("front_left", "m_stone", (8, 0, 104, 40, 64, 112)),
        ("front_right", "m_stone", (72, 0, 104, 104, 64, 112)),
        ("lintel", "m_stone", (40, 48, 104, 72, 64, 112)),
        ("pillar_left", "m_stone", (32, 0, 112, 40, 56, 118)),
        ("pillar_right", "m_stone", (72, 0, 112, 80, 56, 118)),
        ("roof", "m_roof", (-8, 64, -8, 120, 72, 120)),
        ("roof_cap", "m_roof", (24, 72, 24, 88, 84, 88)),
        ("floor", "m_dark", (8, 0, 8, 104, 1, 104)),
        ("ceiling", "m_dark", (8, 62, 8, 104, 64, 104)),
        # Soot-black lining, so the doorway reads as a dark opening, not a lit room.
        ("lining_back", "m_dark", (8, 1, 8, 104, 62, 9)),
        ("lining_left", "m_dark", (8, 1, 9, 9, 62, 103)),
        ("lining_right", "m_dark", (103, 1, 9, 104, 62, 103)),
        ("lining_front_left", "m_dark", (9, 1, 103, 40, 62, 104)),
        ("lining_front_right", "m_dark", (72, 1, 103, 103, 62, 104)),
        ("lining_lintel", "m_dark", (40, 48, 103, 72, 62, 104)),
    ]
    for name, material, box in parts:
        tiled_cuboid(lines, state, name, material, box, c)
    (out / "crypt.obj").write_text("\n".join(lines) + "\n", newline="\n")
    (out / "crypt.mtl").write_text(
        "# Made in Blockbench\nnewmtl m_stone\nmap_Kd crypt_stone.png\nnewmtl m_roof\nmap_Kd crypt_roof.png\n"
        "newmtl m_dark\nmap_Kd crypt_dark.png\n", newline="\n")
    print("wrote", out / "crypt.obj")


def noise_texture(seed, size, fn):
    """size x size RGBA from fn(x, y, rng) -> (r, g, b)."""
    rng = random.Random(seed)
    return [(*fn(x, y, rng), 255) for y in range(size) for x in range(size)]


def shade(c, k):
    return tuple(max(0, min(255, int(v * k))) for v in c)


def town_textures(out):
    oak, plaster = (58, 40, 28), (172, 160, 134)

    def timber(x, y, rng):  # plaster panel framed in dark oak with a diagonal brace
        beam = x < 3 or x > 28 or y < 3 or y > 28 or abs(x - y) < 2
        base = oak if beam else plaster
        return shade(base, 0.85 + rng.random() * 0.25 - (0.12 if beam and (x + y) % 5 == 0 else 0))

    def thatch(x, y, rng):  # straw courses, darker at each course's lower edge
        t = (y % 6) / 6
        return shade((116, 98, 58), 0.65 + t * 0.35 + rng.random() * 0.18 - (0.1 if (x * 7 + y // 6 * 3) % 5 == 0 else 0))

    def door(x, y, rng):  # vertical planks, iron straps
        if y in (7, 8, 23, 24) and 2 < x % 16 < 13:
            return (40, 40, 44)
        if x % 16 in (0, 15) or x % 8 == 0:
            return (34, 22, 14)
        return shade((92, 60, 36), 0.8 + rng.random() * 0.25)

    def window(x, y, rng):  # warm light behind a cross mullion (16 px)
        if x in (0, 15) or y in (0, 15) or x in (7, 8) or y in (7, 8):
            return (40, 28, 18)
        return shade((255, 196, 96), 0.75 + rng.random() * 0.25 - y * 0.015)

    def wood(x, y, rng):
        return shade((104, 72, 44), 0.75 + rng.random() * 0.2 - (0.25 if y % 8 == 0 else 0))

    def cloth(x, y, rng):  # striped awning
        return shade((150, 40, 36) if (x // 8) % 2 else (196, 182, 150), 0.88 + rng.random() * 0.12)

    def water(x, y, rng):
        return shade((26, 40, 52), 0.8 + rng.random() * 0.4)

    for name, fn, size in (("timber", timber, 32), ("thatch", thatch, 32), ("door", door, 32), ("window", window, 16),
                           ("wood", wood, 32), ("cloth", cloth, 32), ("water", water, 32)):
        write_png(out / f"town_{name}.png", noise_texture(sum(map(ord, name)), size, fn), size, size)


def write_model(out, name, parts, center, materials):
    lines = ["# Made in Blockbench (placeholder generated by tools/gen_placeholder_models.py)", f"mtllib {name}.mtl"]
    state = {"v": 0, "n": 0}
    for part in parts:
        obj, material, box = part[:3]
        tiled_cuboid(lines, state, obj, material, box, center, part[3] if len(part) > 3 else 32)
    (out / f"{name}.obj").write_text("\n".join(lines) + "\n", newline="\n")
    mtl = "# Made in Blockbench\n" + "".join(f"newmtl {m}\nmap_Kd {png}\n" for m, png in materials.items())
    (out / f"{name}.mtl").write_text(mtl, newline="\n")
    print("wrote", out / f"{name}.obj")


def house(out):
    """Timber-framed cottage, 6 x 5 m, door on the +Z side, stepped thatch roof (ridge along X)."""
    parts = [
        ("base", "m_stone", (0, 0, 0, 96, 8, 80)),
        ("walls", "m_timber", (2, 8, 2, 94, 52, 78)),
        ("door", "m_door", (32, 8, 78, 64, 40, 79)),
        ("window_front_left", "m_window", (10, 24, 78, 26, 40, 79), 16),
        ("window_front_right", "m_window", (70, 24, 78, 86, 40, 79), 16),
        ("window_east", "m_window", (94, 24, 32, 95, 40, 48), 16),
        ("window_west", "m_window", (1, 24, 32, 2, 40, 48), 16),
        ("chimney", "m_stone", (72, 40, 16, 84, 100, 28)),
    ]
    for i in range(6):
        parts.append((f"roof_{i}", "m_thatch", (-4, 52 + 6 * i, -4 + 7 * i, 100, 58 + 6 * i, 84 - 7 * i)))
    write_model(out, "house", parts, (48, 40), {
        "m_stone": "crypt_stone.png", "m_timber": "town_timber.png", "m_door": "town_door.png",
        "m_window": "town_window.png", "m_thatch": "town_thatch.png"})


def well(out):
    """Stone well, 2 x 2 m, with a little roof on two posts."""
    parts = [
        ("ring_n", "m_stone", (0, 0, 0, 32, 14, 4)), ("ring_s", "m_stone", (0, 0, 28, 32, 14, 32)),
        ("ring_w", "m_stone", (0, 0, 4, 4, 14, 28)), ("ring_e", "m_stone", (28, 0, 4, 32, 14, 28)),
        ("water", "m_water", (4, 0, 4, 28, 9, 28)),
        ("post_w", "m_wood", (2, 14, 14, 5, 40, 18)), ("post_e", "m_wood", (27, 14, 14, 30, 40, 18)),
        ("beam", "m_wood", (2, 34, 15, 30, 36, 17)),
        ("roof_0", "m_thatch", (-3, 40, 4, 35, 44, 28)), ("roof_1", "m_thatch", (-3, 44, 10, 35, 48, 22)),
    ]
    write_model(out, "well", parts, (16, 16), {
        "m_stone": "crypt_stone.png", "m_water": "town_water.png", "m_wood": "town_wood.png", "m_thatch": "town_thatch.png"})


def stall(out):
    """Merchant's stall, 3 x 2 m: counter on the +Z side, striped awning; the merchant stands behind."""
    parts = [
        ("counter", "m_wood", (0, 0, 22, 48, 16, 32)),
        ("post_nw", "m_wood", (0, 0, 0, 3, 40, 3)), ("post_ne", "m_wood", (45, 0, 0, 48, 40, 3)),
        ("post_sw", "m_wood", (0, 16, 29, 3, 40, 32)), ("post_se", "m_wood", (45, 16, 29, 48, 40, 32)),
        ("awning", "m_cloth", (-2, 40, -2, 50, 43, 36)),
        ("crate", "m_wood", (34, 16, 23, 44, 24, 31)),
    ]
    write_model(out, "stall", parts, (24, 16), {"m_wood": "town_wood.png", "m_cloth": "town_cloth.png"})


def main():
    out = Path(__file__).resolve().parent.parent / "game/sandbox/assets/models"
    out.mkdir(parents=True, exist_ok=True)
    crypt(out)
    town_textures(out)
    house(out)
    well(out)
    stall(out)
    write_png(out / "chest.png", chest_texture(), TEX_W, TEX_H)

    side, lid_side, top, bottom = (0, 0, 14, 10), (0, 10, 14, 5), (16, 0, 14, 14), (16, 14, 14, 14)
    lines = ["# Made in Blockbench (placeholder generated by tools/gen_placeholder_models.py)",
             "mtllib chest.mtl", "usemtl m_chest"]
    state = {"v": 0, "n": 0}
    cuboid(lines, state, 1, 0, 1, 15, 10, 15,
           dict(north=side, south=side, east=side, west=side, up=top, down=bottom))
    cuboid(lines, state, 1, 10, 1, 15, 15, 15,
           dict(north=lid_side, south=lid_side, east=lid_side, west=lid_side, up=top, down=bottom))
    lock = (32, 0, 2, 4)
    cuboid(lines, state, 7, 7, 15, 9, 11, 16,
           dict(north=lock, south=lock, east=lock, west=lock, up=lock, down=lock))
    (out / "chest.obj").write_text("\n".join(lines) + "\n", newline="\n")
    (out / "chest.mtl").write_text("# Made in Blockbench\nnewmtl m_chest\nmap_Kd chest.png\n", newline="\n")
    print("wrote", out / "chest.obj")

    # Slime: one cube with a face on the front (+Z).
    write_png(out / "slime.png", slime_texture(), TEX_W, TEX_H)
    side, face, top, bottom = (0, 0, 12, 10), (16, 0, 12, 10), (32, 0, 12, 12), (48, 0, 12, 12)
    lines = ["# Made in Blockbench (placeholder generated by tools/gen_placeholder_models.py)",
             "mtllib slime.mtl", "usemtl m_slime"]
    state = {"v": 0, "n": 0}
    cuboid(lines, state, 2, 0, 2, 14, 10, 14,
           dict(north=side, south=face, east=side, west=side, up=top, down=bottom))
    (out / "slime.obj").write_text("\n".join(lines) + "\n", newline="\n")
    (out / "slime.mtl").write_text("# Made in Blockbench\nnewmtl m_slime\nmap_Kd slime.png\n", newline="\n")
    print("wrote", out / "slime.obj")


if __name__ == "__main__":
    main()
