"""Tests of the Squadfare map exporter (stdlib unittest). Run:

    python -m unittest discover -s tools/squadfare -p "test_*.py" -v

The sidecar round-trip and the committed-file checks need nothing else. The spot checks and the
counts against the .tres need the Squadfare source (SQUADFARE_SOURCE, default
C:\\softdev\\reference\\squadfare) and are skipped without it.
"""

import json
import os
import random
import re
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_maps  # noqa: E402
import godot_text  # noqa: E402
import tiles_format  # noqa: E402

SOURCE = os.environ.get("SQUADFARE_SOURCE", export_maps.DEFAULT_SOURCE)
HAVE_SOURCE = os.path.isdir(os.path.join(SOURCE, "Maps"))
OUT = export_maps.DEFAULT_OUT

# Grid sizes, from port/SOURCE_INDEX.md and each .tres.
SIZES = {"gym": (100, 100), "zoo": (100, 100), "basic_level": (50, 100), "flatland": (100, 100),
         "overworld": (100, 100), "protoworld": (100, 100), "riverlands": (100, 200),
         "mountain_pass": (200, 200), "small_test_arena": None}


class SidecarFormat(unittest.TestCase):
    def random_grid(self, w, h, seed):
        rng = random.Random(seed)
        g = tiles_format.TileGrid(w, h)
        for i in range(w * h):
            g.level[i] = rng.randint(-32768, 32767)
            g.preset[i] = rng.randint(0, 7)
            g.rotation[i] = rng.randint(0, 3)
            g.material[i] = rng.randint(0, 255)
            g.color[3 * i:3 * i + 3] = bytes(rng.randint(0, 255) for _ in range(3))
        return g

    def test_round_trip(self):
        for w, h in ((1, 1), (3, 5), (64, 17)):
            g = self.random_grid(w, h, w * 31 + h)
            data = tiles_format.to_bytes(g)
            self.assertEqual(len(data), 16 + w * h * 8)
            back = tiles_format.from_bytes(data)
            self.assertEqual(back, g)
            self.assertEqual(tiles_format.to_bytes(back), data)

    def test_layout(self):
        g = tiles_format.TileGrid(3, 2)
        i = 1 * 3 + 2                      # tile (x 2, z 1): row-major, z then x
        g.level[i], g.preset[i], g.rotation[i], g.material[i] = -3, 7, 2, 9
        g.color[3 * i:3 * i + 3] = b"\x01\x02\x03"
        data = tiles_format.to_bytes(g)
        self.assertEqual(data[:16], b"DGTL\x01\x00\x00\x00\x03\x00\x00\x00\x02\x00\x00\x00")
        n = 6
        self.assertEqual(data[16 + 2 * i:16 + 2 * i + 2], b"\xfd\xff")   # i16 little-endian
        self.assertEqual(data[16 + 2 * n + i], 7)
        self.assertEqual(data[16 + 3 * n + i], 2)
        self.assertEqual(data[16 + 4 * n + i], 9)
        self.assertEqual(data[16 + 5 * n + 3 * i:16 + 5 * n + 3 * i + 3], b"\x01\x02\x03")
        self.assertEqual(tiles_format.from_bytes(data).tile(2, 1),
                         {"level": -3, "preset": 7, "rotation": 2, "material": 9, "color": (1, 2, 3)})

    def test_rejects_bad_files(self):
        good = tiles_format.to_bytes(tiles_format.TileGrid(2, 2))
        for bad in (b"", b"XXXX" + good[4:], good[:-1], good + b"\x00",
                    good[:4] + b"\x02" + good[5:]):
            with self.assertRaises(ValueError):
                tiles_format.from_bytes(bad)


class GodotText(unittest.TestCase):
    def test_rows(self):
        rows = godot_text._parse_rows('[[SubResource("a"), SubResource("b")], [SubResource("c"), SubResource("a")]]')
        self.assertEqual(rows, [["a", "b"], ["c", "a"]])
        with self.assertRaises(ValueError):
            godot_text._parse_rows('[[SubResource("a"), null]]')

    def test_transform_and_yaw(self):
        # A 90 degree turn left (about +Y): Godot writes the basis rows, then the origin.
        t = godot_text.parse_transform("Transform3D(0, 0, 1, 0, 1, 0, -1, 0, 0, 4, 5, 6)")
        self.assertAlmostEqual(godot_text.yaw_degrees(t), 90.0)
        self.assertEqual(t[1], (4.0, 5.0, 6.0))
        child = godot_text.compose(t, (godot_text.IDENTITY[0], (0.0, 0.0, -1.0)))  # 1 m forward
        self.assertEqual(tuple(round(v, 6) for v in child[1]), (3.0, 5.0, 6.0))    # forward is -x

    def test_color_rounding(self):
        self.assertEqual(export_maps.color_byte(0.3), 77)   # Godot's Color(0.3, 0.8, 0.3) default
        self.assertEqual(export_maps.color_byte(0.8), 204)
        self.assertEqual(export_maps.color_byte(1.0), 255)


class CommittedMaps(unittest.TestCase):
    """The files in game/squadfare/assets/maps follow the contract (port/AGENTS.md)."""

    def test_levels(self):
        for name, size in SIZES.items():
            with self.subTest(map=name):
                with open(os.path.join(OUT, name + ".SFlevel"), encoding="utf-8") as f:
                    level = json.load(f)
                self.assertEqual(level["name"], name)
                self.assertTrue(level["title"])
                self.assertIsInstance(level["description"], str)
                self.assertTrue(set(level["modes"]) <= set(export_maps.MODES) and level["modes"])
                self.assertEqual(sum(e["type"] == "player_start" for e in level["entities"]), 1)
                for e in level["entities"]:
                    self.assertIsInstance(e["type"], str)
                    self.assertEqual(len(e["pos"]), 3)
                    self.assertIsInstance(e["yaw"], (int, float))
                tiles_path = os.path.join(OUT, name + ".tiles")
                if size is None:
                    self.assertNotIn("tiles", level)
                    self.assertFalse(os.path.exists(tiles_path))
                    continue
                self.assertEqual(level["tiles"], f"maps/{name}.tiles")
                g = tiles_format.read(tiles_path)
                self.assertEqual((g.width, g.height), size)


def source_tile(text, rows_ids, width, x, z):
    """A tile straight from the .tres text, by plain search (independent of the streaming reader)."""
    rid = rows_ids[z * width + x]
    m = re.search(r'\[sub_resource type="Resource" id="%s"\]\n(.*?)(?:\n\n|\Z)' % re.escape(rid), text, re.S)
    fields = {"level": 0, "tile_id": 0, "rotation": 0, "material_id": 0, "vertex_color": "Color(0.3, 0.8, 0.3, 1)"}
    for line in m.group(1).splitlines():
        k, _, v = line.partition(" = ")
        fields[k] = v
    c = [float(v) for v in re.findall(r"[-\d.e]+", fields["vertex_color"])[:3]]
    return {"level": int(fields["level"]), "preset": min(max(int(fields["tile_id"]), 0), 7),
            "rotation": int(fields["rotation"]) % 4, "material": int(fields["material_id"]),
            "color": tuple(int(v * 255 + 0.5) for v in c)}


@unittest.skipUnless(HAVE_SOURCE, "Squadfare source not found (set SQUADFARE_SOURCE)")
class AgainstSource(unittest.TestCase):
    def test_counts_and_spot_checks(self):
        for name, size in SIZES.items():
            if size is None:
                continue
            with self.subTest(map=name):
                m = export_maps.export_map(SOURCE, name)
                with open(m.world_data, encoding="utf-8") as f:
                    text = f.read()
                tiles_line = next(l for l in text.splitlines() if l.startswith("tiles = "))
                ids = re.findall(r'SubResource\("([^"]+)"\)', tiles_line)
                rows = tiles_line.count("], [") + 1
                w, h = size
                self.assertEqual(len(ids), w * h, "tile count in the .tres")
                self.assertEqual(rows, h, "row count in the .tres")
                g = tiles_format.read(os.path.join(OUT, name + ".tiles"))
                self.assertEqual(g, m.grid, "committed sidecar is a fresh export")
                # Spot checks: corners, the middle, and the first tiles with a preset, a rotation,
                # a level, a material other than the first tile's, and a colour other than the default.
                picks = {(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1), (w // 2, h // 2)}
                first = g.tile(0, 0)
                wanted = [lambda t: t["preset"] != 0, lambda t: t["rotation"] != 0,
                          lambda t: t["level"] != 0, lambda t: t["level"] < 0,
                          lambda t: t["material"] != first["material"], lambda t: t["color"] != (77, 204, 77)]
                for want in wanted:
                    hit = next(((x, z) for z in range(h) for x in range(w) if want(g.tile(x, z))), None)
                    if hit:
                        picks.add(hit)
                for x, z in sorted(picks):
                    self.assertEqual(g.tile(x, z), source_tile(text, ids, w, x, z), f"tile ({x},{z})")

    def test_check_mode_passes(self):
        self.assertEqual(export_maps.main(["--check", "--source", SOURCE]), 0)


if __name__ == "__main__":
    unittest.main()
