"""Reads the source's gun scenes (Godot .tscn) and prints every primitive mesh as a box in gun space:
centre, size and rotation (XYZ euler degrees), in metres. Cylinders, spheres and tori become boxes of
their bounds. Usage: python tscn_guns.py <guns dir> > guns.json"""
import json, math, re, sys
from pathlib import Path

def mmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
def eye():
    return [[1.0 if i == j else 0.0 for j in range(4)] for i in range(4)]

GUNS = {
    "machine_gun": "MachineGun/MachineGun.tscn",
    "grenade_launcher": "GrenadeLauncher/GrenadeLauncher.tscn",
    "disc_launcher": "DiscLauncher/DiscLauncher.tscn",
    "shotgun": "Shotgun/Shotgun.tscn",
    "laser_rifle": "LaserRifle/LaserRifle.tscn",
    "repair_gun": "RepairGun/RepairGun.tscn",
    "plasma_launcher": "PlasmaBallLauncher/PlasmaBallLauncher.tscn",
    "mortar_gun": "MortarGun/MortarGun.tscn",
}

UNREADABLE = [0.35, 0.35, 0.35]

def parse(path):
    subs, nodes, cur = {}, [], None
    for line in Path(path).read_text(encoding="utf-8").splitlines():
        m = re.match(r'\[sub_resource type="(\w+)" id="([^"]+)"', line)
        if m:
            cur = {"kind": "sub", "type": m[1], "props": {}}
            subs[m[2]] = cur
            continue
        m = re.match(r'\[node name="([^"]+)" type="(\w+)"(?: parent="([^"]*)")?', line)
        if m:
            cur = {"kind": "node", "name": m[1], "type": m[2], "parent": m[3], "props": {}}
            nodes.append(cur)
            continue
        if line.startswith("["):
            cur = None
            continue
        m = re.match(r"([\w/]+) = (.*)", line)
        if m and cur is not None:
            cur["props"][m[1]] = m[2]
    return subs, nodes

def nums(s):
    s = s[s.find("(") + 1:] if "(" in s else s  # past "Transform3D(" / "Vector3("
    return [float(x) for x in re.findall(r"-?[\d.]+(?:e-?\d+)?", s)]

def transform(props):
    t = props.get("transform")
    m = eye()
    if not t:
        return m
    v = nums(t)
    # Godot 4 writes the basis by rows (x.x, y.x, z.x, x.y, ...), then the origin.
    for i in range(3):
        m[i][0:3] = v[3 * i:3 * i + 3]
        m[i][3] = v[9 + i]
    return m

def mesh_size(sub):
    p, t = sub["props"], sub["type"]
    f = lambda k, d: float(p[k]) if k in p else d
    if t == "BoxMesh":
        return nums(p["size"]) if "size" in p else [1, 1, 1]
    if t == "CylinderMesh":
        r = max(f("top_radius", 0.5), f("bottom_radius", 0.5))
        return [2 * r, f("height", 2.0), 2 * r]
    if t == "SphereMesh":
        r = f("radius", 0.5)
        return [2 * r, f("height", 1.0), 2 * r]
    if t == "PrismMesh":  # its bounds (a vehicle's seat)
        return nums(p["size"]) if "size" in p else [1, 1, 1]
    if t == "TorusMesh":
        o = f("outer_radius", 1.0)
        i = f("inner_radius", 0.5)
        return [2 * o, o - i, 2 * o]
    return None

def euler_xyz(r):
    # Blockbench applies Z, then Y, then X (R = Rx * Ry * Rz on column vectors)... use ZYX extraction
    # for R = Rx @ Ry @ Rz.
    y = math.asin(max(-1, min(1, r[0][2])))
    if abs(r[0][2]) < 0.9999:
        x = math.atan2(-r[1][2], r[2][2])
        z = math.atan2(-r[0][1], r[0][0])
    else:
        x = math.atan2(r[2][1], r[1][1])
        z = 0.0
    return [math.degrees(x), math.degrees(y), math.degrees(z)]

def gun(path):
    subs, nodes = parse(path)
    world = {}
    out = []
    muzzle = None
    for i, n in enumerate(nodes):
        local = transform(n["props"])
        par = n["parent"]
        if par is None:
            w = local
            key = "."
        else:
            w = mmul(world[par], local)
            key = n["name"] if par == "." else par + "/" + n["name"]
        world[key] = w
        if n["name"] == "Muzzle":
            muzzle = [w[i][3] for i in range(3)]
        mesh = n["props"].get("mesh", "")
        m = re.match(r'SubResource\("([^"]+)"\)', mesh)
        if n["type"] != "MeshInstance3D" or not m:
            continue
        size = mesh_size(subs[m[1]])
        if size is None:
            continue
        cols = [[w[i][j] for i in range(3)] for j in range(3)]
        scale = [math.sqrt(sum(c * c for c in col)) for col in cols]
        # Gram-Schmidt on the axes: the nearest rotation, dropping any shear.
        def norm(v):
            l = math.sqrt(sum(c * c for c in v)) or 1.0
            return [c / l for c in v]
        def dot(a, b):
            return sum(x * y for x, y in zip(a, b))
        x = norm(cols[0])
        y = norm([b - dot(cols[1], x) * a for a, b in zip(x, cols[1])])
        z = [x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0]]
        rot = [[x[i], y[i], z[i]] for i in range(3)]
        colour = None
        mat = n["props"].get("surface_material_override/0") or subs[m[1]]["props"].get("material", "")
        mm = re.match(r'SubResource\("([^"]+)"\)', mat)
        if mm and "albedo_color" in subs[mm[1]]["props"]:
            colour = nums(subs[mm[1]]["props"]["albedo_color"])[:3]
        elif mat.startswith("ExtResource"):
            colour = UNREADABLE  # a binary .material (MachineGun.material): not readable here
        else:
            colour = [1.0, 1.0, 1.0]  # Godot's default material
        out.append({
            "colour": [round(c, 4) for c in colour],
            "name": n["name"],
            "shape": subs[m[1]]["type"],
            "centre": [round(w[i][3], 4) for i in range(3)],
            "size": [round(s * k, 4) for s, k in zip(size, scale)],
            "rotation": [round(a, 2) for a in euler_xyz(rot)],
        })
    return {"parts": out, "muzzle": [round(c, 4) for c in muzzle] if muzzle else None}

if __name__ == "__main__":  # imported by tools/vehicles/build_vehicles.py for gun()
    root = Path(sys.argv[1])
    print(json.dumps({gid: gun(root / rel) for gid, rel in GUNS.items()}, indent=1))
