"""Writes the tile test map, assets/maps/tiles_test.json and tiles_test.tiles (dangine_tiles, docs/engine/tiles.md).

32 x 24 tiles (2 x 2 chunks), level 0 and green, with:
  - a lane (z 4..7) of path from the start east up two slope tiles (x 8, 9) onto a plateau 1 m up (x 10..17, z 2..9);
  - a cliff 3 m up east of the plateau (x 18..21, z 2..9), grey: the player walking east stops at x = 18;
  - every preset in every rotation (preset p at x 20 + p, rotation r at z 12 + r), level 1, the odd presets grass;
  - a patch of grass (material 6) at x 0..7, z 16..23.
Run from anywhere: python make_tiles_test.py
"""
import json
import os
import struct

W, H = 32, 24
FLAT, PEAK, SLOPE, INNER, OUTER, TOP, BOTTOM, MIDDLE = range(8)
GREEN = (77, 204, 77)

level = [[0] * W for _ in range(H)]
preset = [[FLAT] * W for _ in range(H)]
rotation = [[0] * W for _ in range(H)]
material = [[0] * W for _ in range(H)]
color = [[GREEN] * W for _ in range(H)]

for z in range(4, 8):
    for x in range(2, 10):
        material[z][x] = 1  # path
    preset[z][8], rotation[z][8], level[z][8] = SLOPE, 3, 0  # rises east: 0 -> 0.5 m
    preset[z][9], rotation[z][9], level[z][9] = SLOPE, 3, 1  # 0.5 -> 1 m
for z in range(2, 10):
    for x in range(10, 18):
        level[z][x] = 2  # the plateau, 1 m
    for x in range(18, 22):
        level[z][x] = 6  # the cliff, 3 m
        color[z][x] = (128, 128, 128)
for p in range(8):
    for r in range(4):
        x, z = 20 + p, 12 + r
        level[z][x], preset[z][x], rotation[z][x] = 1, p, r
        color[z][x] = (200, 170 + 10 * r, 90)
        if p % 2:
            material[z][x] = 6
for z in range(16, 24):
    for x in range(0, 8):
        material[z][x] = 6  # grass

here = os.path.dirname(os.path.abspath(__file__))
maps = os.path.normpath(os.path.join(here, "..", "..", "assets", "maps"))
cells = [(x, z) for z in range(H) for x in range(W)]
with open(os.path.join(maps, "tiles_test.tiles"), "wb") as f:
    f.write(b"DGTL" + struct.pack("<III", 1, W, H))
    f.write(struct.pack("<%dh" % (W * H), *[level[z][x] for x, z in cells]))
    f.write(bytes(preset[z][x] for x, z in cells))
    f.write(bytes(rotation[z][x] for x, z in cells))
    f.write(bytes(material[z][x] for x, z in cells))
    f.write(bytes(c for x, z in cells for c in color[z][x]))

level_json = {
    "name": "tiles_test",
    "title": "Tile test",
    "description": "dangine_tiles' test map: a slope up to a plateau, a cliff, every preset in every rotation.",
    "modes": ["free"],
    "tiles": "maps/tiles_test.tiles",
    "entities": [
        {"type": "player_start", "pos": [3.5, 0, 5.5], "yaw": 90},
        {"type": "command", "pos": [25.5, 0, 20.5]},
    ],
}
with open(os.path.join(maps, "tiles_test.json"), "w", newline="\n") as f:
    f.write("{\n")
    items = list(level_json.items())
    for i, (k, v) in enumerate(items):
        if k == "entities":
            f.write('  "entities": [\n')
            f.write(",\n".join("    " + json.dumps(e) for e in v))
            f.write("\n  ]")
        else:
            f.write("  %s: %s" % (json.dumps(k), json.dumps(v)))
        f.write(",\n" if i + 1 < len(items) else "\n")
    f.write("}\n")
print("wrote tiles_test.json and tiles_test.tiles (%d x %d) in %s" % (W, H, maps))
