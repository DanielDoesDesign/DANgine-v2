"""Checks the structure of an exported cave fixture .glb with the standard library only.

    python check_glb.py <cave_fixture.glb>
    blender -b --factory-startup --python-exit-code 1 --python check_glb.py -- <cave_fixture.glb>

Expects what make_fixture.py builds: area nodes with dg_area extras, the portal with dg_portal, a
collision node with dg_collision, the renamed boulder, an embedded image with nearest filtering, and
+Y up (floor normals point +Y, a boulder placed at Blender (x, y, z) sits at glTF (x, z, -y)).
Exit code 1 on the first failed check."""

import json
import struct
import sys

failures = []


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)


def read_glb(path):
    data = open(path, "rb").read()
    magic, version, length = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67 and version == 2, "not a glTF 2 binary"
    offset, doc, binary = 12, None, None
    while offset < length:
        size, kind = struct.unpack_from("<II", data, offset)
        chunk = data[offset + 8: offset + 8 + size]
        if kind == 0x4E4F534A:
            doc = json.loads(chunk)
        elif kind == 0x004E4942:
            binary = chunk
        offset += 8 + size
    return doc, binary


def vec3s(doc, binary, accessor_index):
    acc = doc["accessors"][accessor_index]
    view = doc["bufferViews"][acc["bufferView"]]
    assert acc["componentType"] == 5126 and acc["type"] == "VEC3"
    stride = view.get("byteStride", 12)
    base = view.get("byteOffset", 0) + acc.get("byteOffset", 0)
    return [struct.unpack_from("<fff", binary, base + i * stride) for i in range(acc["count"])]


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    doc, binary = read_glb(args[0])
    nodes = doc["nodes"]
    by_name = {n.get("name"): n for n in nodes}
    roots = [nodes[i] for i in doc["scenes"][doc.get("scene", 0)]["nodes"]]

    areas = {n["extras"]["dg_area"]: n for n in roots if "dg_area" in n.get("extras", {})}
    check(sorted(areas) == ["hall", "start"], f"root area nodes start and hall (got {sorted(areas)})")
    check(len(roots) == len(areas), "every root node is an area node")
    check(areas.get("hall", {}).get("extras", {}).get("dg_ambient") is not None,
          "AREA_hall carries its dg_ambient collection property")

    def children(area):
        return {nodes[i]["name"] for i in areas.get(area, {}).get("children", [])}

    check(children("start") == {"start_rock", "PORTAL_start__hall", "start_floor_col"},
          f"AREA_start children (got {sorted(children('start'))})")
    check(children("hall") == {"hall_rock", "boulder", "boulder_2"}, f"AREA_hall children (got {sorted(children('hall'))})")

    portal = by_name.get("PORTAL_start__hall", {})
    check(portal.get("extras", {}).get("dg_portal") == ["start", "hall"], "portal node has dg_portal [start, hall]")
    col = by_name.get("start_floor_col", {})
    check(col.get("extras", {}).get("dg_collision") is True, "start_floor_col has dg_collision true")
    check(not any("dg_collision" in n.get("extras", {}) for n in nodes if n.get("name") != "start_floor_col"),
          "only the _col node is marked as collision")
    check(not any("." in n.get("name", "") for n in nodes), "no '.001'-style names in the export")

    images = doc.get("images", [])
    check(len(images) >= 1 and all("bufferView" in im for im in images), "image embedded in the binary chunk")
    samplers = doc.get("samplers", [])
    check(bool(samplers) and all(s.get("magFilter") == 9728 for s in samplers), "textures use nearest filtering")
    check(all(p.get("mode", 4) == 4 for m in doc["meshes"] for p in m["primitives"]), "all primitives are triangles")

    rock = by_name.get("start_rock", {})
    prim = doc["meshes"][rock["mesh"]]["primitives"][0]
    pos = vec3s(doc, binary, prim["attributes"]["POSITION"])
    nrm = vec3s(doc, binary, prim["attributes"]["NORMAL"])
    floor = [n for p, n in zip(pos, nrm) if abs(p[1]) < 0.01]
    up = sum(1 for n in floor if n[1] > 0.9)
    down = sum(1 for n in floor if n[1] < -0.9)
    check(up > len(floor) // 3 and down == 0, f"+Y up: floor normals point +Y ({up} up, {down} down of {len(floor)})")
    check(max(p[1] for p in pos) > 2.5, "+Y up: the room's ceiling is near y = 3")
    t = by_name.get("boulder", {}).get("translation", [0, 0, 0])
    check(all(abs(a - b) < 1e-4 for a, b in zip(t, (11.5, 0.5, -1.5))),
          f"+Y up: boulder at Blender (11.5, 1.5, 0.5) exports at (11.5, 0.5, -1.5) (got {t})")

    if failures:
        print(f"check_glb: {len(failures)} check(s) failed")
        sys.exit(1)
    print("check_glb: all checks passed")


main()
