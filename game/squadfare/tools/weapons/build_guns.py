"""Builds the guns from guns.json (tscn_guns.py, the source's gun scenes) as
  - game/squadfare/assets/models/guns/<id>/<id>.obj, .mtl and a 16x16 palette .png (the game's), and
  - game/squadfare/tools/weapons/<id>.bbmodel (Blockbench, free format: open it to edit the gun, then
    File > Export > OBJ over the asset).
Each part is a cube (cylinders as square blocks) coloured from the source's albedo_color through a
4x4-cell palette. Units are metres, the gun's space is the source's: +Z forward (the muzzle), +Y up.
Usage: python build_guns.py   (from anywhere)"""
import base64, json, math, struct, uuid, zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ASSETS = HERE.parents[1] / "assets" / "models" / "guns"
BB_UNITS = 16.0  # Blockbench units per metre (its OBJ export divides by 16)

FACES = {  # corner indices (x, y, z bits) counter-clockwise from outside
    "north": (0b100, 0b000, 0b010, 0b110),  # -z
    "south": (0b001, 0b101, 0b111, 0b011),  # +z
    "west": (0b000, 0b001, 0b011, 0b010),   # -x
    "east": (0b101, 0b100, 0b110, 0b111),   # +x
    "down": (0b000, 0b100, 0b101, 0b001),   # -y
    "up": (0b011, 0b111, 0b110, 0b010),     # +y
}


def png(width, height, pixels):
    """RGB rows -> PNG bytes (no library: zlib and struct)."""
    raw = b"".join(b"\0" + bytes(c for px in row for c in px) for row in pixels)
    chunk = lambda tag, data: struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def rotate(p, deg):
    """Rx * Ry * Rz (degrees) applied to p, as Blockbench rotates a cube."""
    x, y, z = p
    rx, ry, rz = (math.radians(a) for a in deg)
    x, y = x * math.cos(rz) - y * math.sin(rz), x * math.sin(rz) + y * math.cos(rz)
    x, z = x * math.cos(ry) + z * math.sin(ry), -x * math.sin(ry) + z * math.cos(ry)
    y, z = y * math.cos(rx) - z * math.sin(rx), y * math.sin(rx) + z * math.cos(rx)
    return x, y, z


SIDES = 16  # a round part's sides (round=True)


def cylinder(p):
    """A CylinderMesh part as a SIDES-sided prism along its local y: (corners, faces). Corners are world
    points; faces are lists of corner indices, counter-clockwise from outside (sides, then the caps)."""
    rx, hy, rz = p["size"][0] / 2, p["size"][1] / 2, p["size"][2] / 2
    corners = []
    for y in (-hy, hy):
        for i in range(SIDES):
            a = 2 * math.pi * i / SIDES
            r = rotate((rx * math.cos(a), y, -rz * math.sin(a)), p["rotation"])
            corners.append([r[k] + p["centre"][k] for k in range(3)])
    faces = [[i, (i + 1) % SIDES, SIDES + (i + 1) % SIDES, SIDES + i] for i in range(SIDES)]
    faces.append(list(range(SIDES - 1, -1, -1)))        # the bottom cap, seen from below
    faces.append([SIDES + i for i in range(SIDES)])      # the top cap
    return corners, faces


def build(gid, gun, assets=ASSETS, bb_dir=HERE, credit="game/squadfare/tools/weapons/build_guns.py from the source's gun scene",
          round_parts=False):
    """round_parts: CylinderMesh parts as round prisms (SIDES sides; Blockbench mesh elements) instead
    of square blocks."""
    colours = []
    for p in gun["parts"]:
        if p["colour"] not in colours:
            colours.append(p["colour"])
    cell = lambda i: ((i % 4) * 4, (i // 4) * 4)
    pixels = [[(0, 0, 0)] * 16 for _ in range(16)]
    for i, c in enumerate(colours):
        cx, cy = cell(i)
        rgb = tuple(round(v * 255) for v in c)
        for y in range(cy, cy + 4):
            for x in range(cx, cx + 4):
                pixels[y][x] = rgb
    image = png(16, 16, pixels)

    out = assets / gid
    out.mkdir(parents=True, exist_ok=True)
    (out / f"{gid}.png").write_bytes(image)
    (out / f"{gid}.mtl").write_text(f"newmtl {gid}\nKd 1 1 1\nmap_Kd {gid}.png\n")
    lines = [f"# {gid}: built by {credit}",
             f"# muzzle {gun['muzzle']}", f"mtllib {gid}.mtl", f"o {gid}"]
    for i, c in enumerate(colours):
        cx, cy = cell(i)
        lines.append(f"vt {(cx + 2) / 16:.4f} {1 - (cy + 2) / 16:.4f}")
    lines.append(f"usemtl {gid}")
    base = 0
    elements = []
    for p in gun["parts"]:
        cx, cy = cell(colours.index(p["colour"]))
        t = colours.index(p["colour"]) + 1
        if round_parts and p.get("shape") == "CylinderMesh":
            corners, faces = cylinder(p)
            lines += [f"v {x:.5f} {y:.5f} {z:.5f}" for x, y, z in corners]
            for face in faces:
                lines.append("f " + " ".join(f"{base + q + 1}/{t}" for q in face))
            base += len(corners)
            c = [v * BB_UNITS for v in p["centre"]]
            keys = [f"v{i}" for i in range(len(corners))]
            uv = [cx + 2, cy + 2]
            elements.append({
                "name": p["name"].lower(), "type": "mesh", "uuid": str(uuid.uuid4()),
                "origin": c, "rotation": [0, 0, 0], "color": 0,
                "vertices": {k: [corners[i][a] * BB_UNITS - c[a] for a in range(3)] for i, k in enumerate(keys)},
                "faces": {f"f{n}": {"vertices": [keys[q] for q in face], "uv": {keys[q]: uv for q in face}, "texture": 0}
                          for n, face in enumerate(faces)},
            })
            continue
        half = [s / 2 for s in p["size"]]
        corners = []
        for bits in range(8):
            local = [half[k] * (1 if bits >> (2 - k) & 1 else -1) for k in range(3)]
            r = rotate(local, p["rotation"])
            corners.append([r[k] + p["centre"][k] for k in range(3)])
        lines += [f"v {x:.5f} {y:.5f} {z:.5f}" for x, y, z in corners]
        for quad in FACES.values():
            lines.append("f " + " ".join(f"{base + q + 1}/{t}" for q in quad))
        base += 8
        c = [v * BB_UNITS for v in p["centre"]]
        s = [v * BB_UNITS for v in p["size"]]
        elements.append({
            "name": p["name"].lower(), "type": "cube", "uuid": str(uuid.uuid4()),
            "from": [c[k] - s[k] / 2 for k in range(3)], "to": [c[k] + s[k] / 2 for k in range(3)],
            "origin": c, "rotation": p["rotation"], "autouv": 0, "color": 0,
            "faces": {f: {"uv": [cx + 1, cy + 1, cx + 3, cy + 3], "texture": 0} for f in FACES},
        })
    (out / f"{gid}.obj").write_text("\n".join(lines) + "\n")

    bbmodel = {
        "meta": {"format_version": "4.10", "model_format": "free", "box_uv": False},
        "name": gid,
        "resolution": {"width": 16, "height": 16},
        "elements": elements,
        "outliner": [e["uuid"] for e in elements],
        "textures": [{
            "name": f"{gid}.png", "id": "0", "uuid": str(uuid.uuid4()), "width": 16, "height": 16,
            "uv_width": 16, "uv_height": 16, "particle": False, "render_mode": "default",
            "source": "data:image/png;base64," + base64.b64encode(image).decode(),
        }],
        "muzzle": gun["muzzle"],
    }
    (bb_dir / f"{gid}.bbmodel").write_text(json.dumps(bbmodel, indent=1))
    return len(elements), len(colours)


if __name__ == "__main__":
    for gid, gun in json.loads((HERE / "guns.json").read_text()).items():
        parts, colours = build(gid, gun)
        print(f"{gid}: {parts} parts, {colours} colours")
