"""Export Squadfare's maps (Godot .tres / .tscn text) into DANgine's tile level format.

For each map: game/squadfare/assets/maps/<name>.tiles (the tile sidecar, tiles_format.py) and
<name>.SFlevel (Squadfare's level file, JSON inside for now; metadata from metadata.tres, entities from the map's .tscn). Formats: port/AGENTS.md.
Guide: docs/squadfare/maps.md. Stdlib only; Godot is not needed.

    python tools/squadfare/export_maps.py                 export all maps
    python tools/squadfare/export_maps.py gym riverlands  export some
    python tools/squadfare/export_maps.py --check         re-export in memory and compare with the
                                                          committed files (and check them against
                                                          the source); exit 1 on any difference
"""

import argparse
import json
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import godot_text  # noqa: E402
import tiles_format  # noqa: E402

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
DEFAULT_SOURCE = r"C:\softdev\reference\squadfare"
DEFAULT_OUT = os.path.join(REPO, "game", "squadfare", "assets", "maps")

# DANgine level name -> folder under Maps/. The scene is metadata.tres map_scene + ".tscn".
MAPS = {
    "gym": "Testing_Gym",
    "zoo": "Testing_Zoo",
    "basic_level": "BasicLevel",
    "flatland": "Flatland",
    "overworld": "Overworld",
    "protoworld": "ProtoWorld",
    "riverlands": "Riverlands",
    "mountain_pass": "MountainPass",
    "small_test_arena": "SmallTestArena",
}

# LevelMeta.GameTypeID order: FREEROAM, WAR, CTF, DEATHMATCH.
MODES = ("free", "war", "ctf", "deathmatch")

# Entity type per instanced scene (file name, lower case); others keep their file name, lower case.
ENTITY_TYPES = {
    "spawn_point": "spawn_point",
    "commandbuilding": "command",
    "flag": "flag",
    "flag_stand": "flag_stand",
    "turret": "turret",
    "generator": "generator",
    "intstation": "inventory_station",
    "spawner": "spawner",
    "enemy_base": "enemy_base",
    "bike_as_physics": "bike",
    "portal_object": "portal",
    "tower": "tower",
}
# Instanced scenes from folders that are dead in the source (port/SOURCE_INDEX.md): not exported.
SKIP_SCENE_PREFIXES = ("res://BlackBox/",)


def res_to_path(source, res_path):
    return os.path.join(source, *res_path[len("res://"):].split("/"))


def color_byte(c):
    """A colour channel to 0..255, rounding half up as Godot's Color.to_rgba32 does (0.3 -> 77)."""
    return max(0, min(255, int(c * 255.0 + 0.5)))


# --- tiles --------------------------------------------------------------------------------------

def build_grid(wd):
    """WorldData -> TileGrid, with checks. Returns (grid, problems)."""
    problems = []
    height = len(wd.rows)
    width = len(wd.rows[0]) if height else 0
    if any(len(r) != width for r in wd.rows):
        problems.append("rows of different lengths")
    if (width, height) != (wd.width, wd.height):
        problems.append(f"tiles array is {width}x{height} but width/height say {wd.width}x{wd.height}")
    if wd.unknown_fields:
        problems.append(f"unknown Tile_Data fields: {sorted(wd.unknown_fields)}")
    grid = tiles_format.TileGrid(width, height)
    cache = {}
    for z, row in enumerate(wd.rows):
        for x, rid in enumerate(row):
            entry = cache.get(rid)
            if entry is None:
                if rid not in wd.records:
                    problems.append(f"tile ({x},{z}) refers to missing record {rid}")
                    continue
                rec = wd.resolved(rid)
                raw = wd.records[rid]
                if not -32768 <= rec["level"] <= 32767:
                    problems.append(f"record {rid} level {rec['level']} out of i16")
                if raw.get("tile_id", 0) != rec["tile_id"] or raw.get("rotation", 0) != rec["rotation"]:
                    problems.append(f"record {rid}: tile_id/rotation clamped as Godot's setters do")
                if not 0 <= rec["material_id"] <= 255:
                    problems.append(f"record {rid} material_id {rec['material_id']} out of u8")
                c = rec["vertex_color"]
                entry = (rec["level"], rec["tile_id"], rec["rotation"], rec["material_id"] & 0xFF,
                         bytes((color_byte(c[0]), color_byte(c[1]), color_byte(c[2]))))
                cache[rid] = entry
            i = z * width + x
            grid.level[i], grid.preset[i], grid.rotation[i], grid.material[i] = entry[:4]
            grid.color[3 * i:3 * i + 3] = entry[4]
    return grid, problems


# --- entities -----------------------------------------------------------------------------------

def _round(v, places=3):
    r = round(v, places)
    return 0.0 if r == 0 else r


def find_terrain(scene):
    """The Terrain node (Terrain.gd, with worldData) or None."""
    for node in scene.nodes:
        if node.name == "Terrain" and "worldData" in node.props:
            return node
    return None


def team_of(node_path):
    for part in node_path.split("/"):
        if part in ("Team1", "Team2"):
            return int(part[-1])
    return None


def export_entities(scene, terrain, problems):
    """Instanced gameplay scenes and Sprite3D props -> level entities, positions in the tile frame
    (relative to the Terrain node: tile (x, z) covers [x, x+1) x [z, z+1))."""
    origin = (0.0, 0.0, 0.0)
    if terrain is not None:
        basis, origin = scene.global_transform(terrain)
        if any(abs(basis[r][c] - (1.0 if r == c else 0.0)) > 1e-6 for r in range(3) for c in range(3)):
            problems.append("Terrain node is rotated or scaled; entities use its origin only")
    terrain_prefix = terrain.path + "/" if terrain is not None else None
    entities, start_taken = [], False
    for node in scene.nodes:
        if terrain_prefix and node.path.startswith(terrain_prefix):
            continue
        entry = None
        if node.instance is not None:
            kind, res = scene.ext.get(node.instance, (None, ""))
            if kind != "PackedScene" or res.startswith(SKIP_SCENE_PREFIXES):
                continue
            stem = os.path.splitext(res.rsplit("/", 1)[-1])[0].lower()
            etype = ENTITY_TYPES.get(stem, stem)
            if etype == "spawn_point" and "spawn_freeroam" in node.groups and not start_taken:
                etype, start_taken = "player_start", True  # the engine starts the player here
            entry = {"type": etype}
        elif node.type == "Sprite3D":
            entry = {"type": "sprite"}
            tex = node.props.get("texture")
            if isinstance(tex, tuple) and tex[0] == "ext":
                entry["texture"] = scene.ext.get(tex[1], (None, ""))[1]
        if entry is None:
            continue
        transform = scene.global_transform(node)
        p = transform[1]
        entry["pos"] = [_round(p[0] - origin[0]), _round(p[1] - origin[1]), _round(p[2] - origin[2])]
        entry["yaw"] = _round(godot_text.yaw_degrees(transform), 1)
        entry["name"] = node.name
        team = team_of(node.path)
        if team is not None:
            entry["team"] = team
        if node.groups:
            entry["groups"] = node.groups
        props = {k: v for k, v in node.props.items()
                 if not isinstance(v, tuple) and not k.startswith("metadata/")}
        if props and entry["type"] != "sprite":
            entry["props"] = props
        entities.append(entry)
    return entities


# --- one map ------------------------------------------------------------------------------------

class MapExport:
    def __init__(self, name):
        self.name = name
        self.level = None        # the level JSON (dict)
        self.grid = None         # TileGrid or None (metadata only)
        self.world_data = None   # path of the .tres read
        self.wd = None
        self.problems = []      # the export is wrong or the source is malformed: fails the run
        self.notes = []         # oddities of the source kept as they are
        self.seconds = 0.0


def world_data_path(source, folder, map_scene, terrain, scene):
    """The map's tile data: the Terrain node's worldData when it is a .tres in the source, else
    Maps/<folder>/<map_scene>.tres (ProtoWorld's points at a moved file); None when there is none
    in text form (SmallTestArena's is only a binary .res)."""
    if terrain is not None:
        ref = terrain.props["worldData"]
        res = scene.ext.get(ref[1], (None, ""))[1] if isinstance(ref, tuple) else ""
        if res.endswith(".tres") and os.path.isfile(res_to_path(source, res)):
            return res_to_path(source, res)
    fallback = os.path.join(source, "Maps", folder, map_scene + ".tres")
    return fallback if os.path.isfile(fallback) else None


def export_map(source, name):
    t0 = time.perf_counter()
    out = MapExport(name)
    folder = MAPS[name]
    map_dir = os.path.join(source, "Maps", folder)
    meta = godot_text.read_resource_fields(os.path.join(map_dir, "metadata.tres"))
    map_scene = meta.get("map_scene", folder)
    scene = godot_text.read_scene(os.path.join(map_dir, map_scene + ".tscn"))
    terrain = find_terrain(scene)

    out.world_data = world_data_path(source, folder, map_scene, terrain, scene)
    if out.world_data is not None:
        out.wd = godot_text.read_world_data(out.world_data)
        out.grid, problems = build_grid(out.wd)
        out.problems += problems

    level = {"name": name, "title": meta.get("display_name", name),
             "description": meta.get("description", ""),
             "modes": [MODES[m] for m in meta.get("supported_modes", []) if 0 <= m < len(MODES)]}
    if meta.get("launch_count", 0):  # LevelMeta.launch_count: the pause menu's level select sorts by it
        level["launch_count"] = meta["launch_count"]
    if out.grid is not None:
        level["tiles"] = f"maps/{name}.tiles"
        # The material table the scene's Terrain uses (dangine_tiles: "all" is the default).
        with open(os.path.join(map_dir, map_scene + ".tscn"), encoding="utf-8") as f:
            if "TestDatabase" in f.read():
                level["materials"] = "test"
    level["entities"] = export_entities(scene, terrain, out.problems)
    if out.grid is not None:
        for e in level["entities"]:
            x, _, z = e["pos"]
            if not (0 <= x < out.grid.width and 0 <= z < out.grid.height):
                out.notes.append(f"entity {e['name']} ({e['type']}) at {e['pos']} is off the grid (as in the source)")
    out.level = level
    out.seconds = time.perf_counter() - t0
    return out


def level_json_text(level):
    """The level JSON as written: one entity per line, so diffs stay readable."""
    head = {k: v for k, v in level.items() if k != "entities"}
    lines = ["{"]
    for k, v in head.items():
        lines.append(f"  {json.dumps(k)}: {json.dumps(v, ensure_ascii=False)},")
    lines.append('  "entities": [')
    ents = [f"    {json.dumps(e, ensure_ascii=False)}" for e in level["entities"]]
    lines.append(",\n".join(ents))
    lines.append("  ]")
    lines.append("}")
    return "\n".join(l for l in lines if l) + "\n"


def summary(m):
    size = f"{m.grid.width}x{m.grid.height}" if m.grid else "no tiles"
    records = f", {len(m.wd.records)} records" if m.wd else ""
    return f"{m.name:17} {size:9} {len(m.level['entities']):3} entities{records}  ({m.seconds:.2f} s)"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("maps", nargs="*", help=f"maps to export (default all): {', '.join(MAPS)}")
    ap.add_argument("--source", default=DEFAULT_SOURCE, help="the Squadfare project (read only)")
    ap.add_argument("--out", default=DEFAULT_OUT, help="where <name>.SFlevel and <name>.tiles go")
    ap.add_argument("--check", action="store_true",
                    help="write nothing: compare a fresh export with the files in --out")
    args = ap.parse_args(argv)

    names = args.maps or list(MAPS)
    unknown = [n for n in names if n not in MAPS]
    if unknown:
        ap.error(f"unknown map(s): {', '.join(unknown)}")
    if not os.path.isdir(os.path.join(args.source, "Maps")):
        ap.error(f"no Maps/ under {args.source} (pass --source)")
    os.makedirs(args.out, exist_ok=True)

    failed = False
    for name in names:
        m = export_map(args.source, name)
        print(summary(m))
        for n in m.notes:
            print(f"  note: {n}")
        for p in m.problems:
            print(f"  problem: {p}")
            failed = True
        text = level_json_text(m.level)
        json_path = os.path.join(args.out, name + ".SFlevel")
        tiles_path = os.path.join(args.out, name + ".tiles")
        if args.check:
            failed |= not check_files(m, text, json_path, tiles_path)
            continue
        with open(json_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        if m.grid is not None:
            tiles_format.write(tiles_path, m.grid)
            if tiles_format.read(tiles_path) != m.grid:
                print("  problem: the sidecar does not read back the same")
                failed = True
        elif os.path.exists(tiles_path):
            os.remove(tiles_path)
    print("check failed" if failed and args.check else ("problems found" if failed else "ok"))
    return 1 if failed else 0


def check_files(m, text, json_path, tiles_path):
    """--check for one map: the committed files equal a fresh export, and agree with the source."""
    ok = True
    try:
        with open(json_path, "r", encoding="utf-8") as f:
            if f.read() != text:
                print(f"  differs: {json_path} (re-run the exporter)")
                ok = False
    except FileNotFoundError:
        print(f"  missing: {json_path}")
        ok = False
    if m.grid is None:
        if os.path.exists(tiles_path):
            print(f"  stray: {tiles_path} (this map has no tiles)")
            ok = False
        return ok
    try:
        committed = tiles_format.read(tiles_path)
    except (FileNotFoundError, ValueError) as e:
        print(f"  bad sidecar {tiles_path}: {e}")
        return False
    if committed != m.grid:
        print(f"  differs: {tiles_path} (re-run the exporter)")
        ok = False
    # Counts against the .tres itself: every tile reference became one tile.
    refs = sum(len(r) for r in m.wd.rows)
    if refs != committed.width * committed.height or (committed.width, committed.height) != (m.wd.width, m.wd.height):
        print(f"  size: .tres has {refs} tiles ({m.wd.width}x{m.wd.height}), sidecar {committed.width}x{committed.height}")
        ok = False
    return ok


if __name__ == "__main__":
    sys.exit(main())
