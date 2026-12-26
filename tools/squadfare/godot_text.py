"""Readers for the Godot 4 text formats Squadfare's maps use (.tres, .tscn), stdlib only.

Only what the map exporter needs: the WorldData tile grid (tiles = [[SubResource(...), ...], ...]
plus one [sub_resource] per tile with its non-default Tile_Data fields), the nodes of a scene with
their transforms, and the LevelMeta fields. Files are read line by line: a map's .tscn holds its
baked meshes (up to 28 MB) and the .tres up to 24 MB.
"""

import math
import re

# Tile_Data defaults (WorldGen/ResourceObjects/TileData.gd): a .tres record leaves these out.
TILE_DEFAULTS = {"level": 0, "tile_id": 0, "rotation": 0, "material_id": 0,
                 "vertex_color": (0.3, 0.8, 0.3, 1.0)}
MAX_TILE_ID = 7      # Tile_Data.max_tile_id: the setter clamps tile_id to 0..7
MAX_ROTATION = 3     # the setter wraps rotation % 4
# WorldData defaults (WorldGen/ResourceObjects/WorldData.gd).
WORLD_DEFAULTS = {"width": 100, "height": 100}

_HEADER = re.compile(r'^\[(\w+)\s*(.*)\]\s*$')
_ATTR = re.compile(r'(\w+)=("(?:[^"\\]|\\.)*"|\[[^\]]*\]|\w+\([^)]*\)|[^\s\]]+)')
_EXT_REF = re.compile(r'ExtResource\("([^"]+)"\)')
_TOKEN = re.compile(r'SubResource\("([^"]+)"\)|(\[)|(\])|(null)|([^\s,\[\]]+)')


def _attrs(text):
    out = {}
    for key, value in _ATTR.findall(text):
        if value.startswith('"'):
            value = value[1:-1]
        out[key] = value
    return out


def parse_value(text):
    """A Godot text value as Python: int, float, bool, str, Color/VectorN tuples; None if unknown."""
    text = text.strip()
    if text.startswith('"') and text.endswith('"'):
        return text[1:-1]
    if text in ("true", "false"):
        return text == "true"
    try:
        return int(text)
    except ValueError:
        pass
    try:
        return float(text)
    except ValueError:
        pass
    m = re.match(r'^(Color|Vector[234]i?)\(([^)]*)\)$', text)
    if m:
        return tuple(float(v) for v in m.group(2).split(","))
    m = re.match(r'^Array\[int\]\(\[([^\]]*)\]\)$', text)
    if m:
        return [int(v) for v in m.group(1).split(",") if v.strip()]
    return None


class WorldData:
    """A WorldData .tres: grid size and, per tile, its resolved Tile_Data fields."""

    def __init__(self):
        self.width_field = None       # the width / height lines, when the file has them
        self.height_field = None
        self.rows = []                # rows[z] = list of sub_resource ids
        self.records = {}             # id -> dict of the fields the record sets
        self.unknown_fields = set()   # Tile_Data fields this reader does not know

    @property
    def width(self):
        return self.width_field if self.width_field is not None else WORLD_DEFAULTS["width"]

    @property
    def height(self):
        return self.height_field if self.height_field is not None else WORLD_DEFAULTS["height"]

    def resolved(self, rid):
        """A tile record with the defaults filled in and the setters applied (clamp, wrap)."""
        rec = dict(TILE_DEFAULTS)
        rec.update(self.records[rid])
        rec["tile_id"] = min(max(rec["tile_id"], 0), MAX_TILE_ID)
        rec["rotation"] = rec["rotation"] % (MAX_ROTATION + 1)
        return rec


def read_world_data(path):
    """Stream a WorldData .tres. Raises ValueError when the tiles array is malformed."""
    wd = WorldData()
    tile_script_ids = set()
    current = None          # (id, fields) of the sub_resource being read
    current_script = None
    in_resource = False

    def close():
        if current is not None and current_script in tile_script_ids:
            wd.records[current[0]] = current[1]

    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            if line.startswith("["):
                m = _HEADER.match(line)
                if not m:
                    continue
                kind, attrs = m.group(1), _attrs(m.group(2))
                close()
                current, current_script, in_resource = None, None, False
                if kind == "ext_resource" and attrs.get("path", "").endswith("/TileData.gd"):
                    tile_script_ids.add(attrs["id"])
                elif kind == "sub_resource":
                    current = (attrs["id"], {})
                elif kind == "resource":
                    in_resource = True
                continue
            key, sep, value = line.partition(" = ")
            if not sep:
                continue
            if current is not None:
                if key == "script":
                    m = _EXT_REF.search(value)
                    current_script = m.group(1) if m else None
                elif key in ("level", "tile_id", "rotation", "material_id"):
                    current[1][key] = int(value)
                elif key == "vertex_color":
                    current[1][key] = parse_value(value)
                else:
                    wd.unknown_fields.add(key)
            elif in_resource:
                if key == "width":
                    wd.width_field = int(value)
                elif key == "height":
                    wd.height_field = int(value)
                elif key == "tiles":
                    wd.rows = _parse_rows(value)
    close()
    return wd


def _parse_rows(text):
    """tiles = [[SubResource("a"), ...], [...]] -> list of rows of ids."""
    rows, row, depth = [], None, 0
    for sub, opening, closing, null, other in _TOKEN.findall(text):
        if opening:
            depth += 1
            if depth == 2:
                row = []
            elif depth > 2:
                raise ValueError("tiles nested deeper than rows")
        elif closing:
            if depth == 2:
                rows.append(row)
                row = None
            depth -= 1
        elif sub:
            if depth != 2:
                raise ValueError("tile outside a row")
            row.append(sub)
        else:
            raise ValueError(f"unexpected token in tiles: {null or other!r}")
    if depth != 0:
        raise ValueError("unbalanced brackets in tiles")
    return rows


def read_resource_fields(path):
    """The [resource] section's fields of a small .tres (metadata.tres), parsed."""
    out, in_resource = {}, False
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            if line.startswith("["):
                in_resource = line.startswith("[resource]")
                continue
            key, sep, value = line.rstrip("\n").partition(" = ")
            if in_resource and sep:
                out[key] = parse_value(value)
    return out


# --- scenes -------------------------------------------------------------------------------------

IDENTITY = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)), (0.0, 0.0, 0.0)


def parse_transform(text):
    """Transform3D(...) -> (basis rows, origin). Godot writes the basis row by row, then the origin."""
    v = [float(x) for x in text[text.index("(") + 1:text.rindex(")")].split(",")]
    return (tuple(v[0:3]), tuple(v[3:6]), tuple(v[6:9])), tuple(v[9:12])


def compose(parent, local):
    """parent * local for (basis rows, origin) transforms."""
    pb, po = parent
    lb, lo = local
    basis = tuple(tuple(sum(pb[r][k] * lb[k][c] for k in range(3)) for c in range(3)) for r in range(3))
    origin = tuple(sum(pb[r][k] * lo[k] for k in range(3)) + po[r] for r in range(3))
    return basis, origin


def yaw_degrees(transform):
    """Rotation about +Y (counter-clockwise from above, 0 = facing -Z), from the basis Z column."""
    b = transform[0]
    return math.degrees(math.atan2(b[0][2], b[2][2]))


class Node:
    def __init__(self, path, attrs):
        self.path = path
        self.name = attrs.get("name", "")
        self.type = attrs.get("type")
        self.parent = attrs.get("parent")
        m = _EXT_REF.search(attrs.get("instance", ""))
        self.instance = m.group(1) if m else None
        self.groups = re.findall(r'"([^"]*)"', attrs.get("groups", ""))
        self.local = IDENTITY
        self.props = {}          # other scalar properties (int, float, bool, string, ExtResource id)
        self.global_ = None


class Scene:
    def __init__(self):
        self.ext = {}            # ext_resource id -> (type, path)
        self.nodes = []          # in file order
        self.by_path = {}

    def global_transform(self, node):
        if node.global_ is None:
            parent = self.by_path.get(node.parent) if node.parent is not None else None
            node.global_ = compose(self.global_transform(parent), node.local) if parent else node.local
        return node.global_


def read_scene(path):
    """Stream a .tscn: its ext_resources and nodes (header attributes, transform, scalar properties).
    Sub_resource bodies (meshes, shapes) are skipped."""
    scene = Scene()
    node = None
    with open(path, "r", encoding="utf-8") as f:
        for line in f:
            if line.startswith("["):
                m = _HEADER.match(line)
                node = None
                if not m:
                    continue
                kind, attrs = m.group(1), _attrs(m.group(2))
                if kind == "ext_resource":
                    scene.ext[attrs["id"]] = (attrs.get("type"), attrs.get("path", ""))
                elif kind == "node":
                    parent = attrs.get("parent")
                    name = attrs.get("name", "")
                    node_path = "." if parent is None else (name if parent == "." else f"{parent}/{name}")
                    node = Node(node_path, attrs)
                    scene.nodes.append(node)
                    scene.by_path[node_path] = node
                continue
            if node is None or len(line) > 4096:
                continue
            key, sep, value = line.rstrip("\n").partition(" = ")
            if not sep:
                continue
            if key == "transform":
                node.local = parse_transform(value)
            else:
                m = _EXT_REF.fullmatch(value)
                if m:
                    node.props[key] = ("ext", m.group(1))
                else:
                    parsed = parse_value(value)
                    if isinstance(parsed, (bool, int, float, str)):
                        node.props[key] = parsed
    return scene
