"""Builds the starter cave: two rooms joined by a tunnel, cut into two areas by one portal.

Used by the New cave operator and by make_fixture.py. Blender coordinates (+Z up), metres."""

import random

import bmesh
import bpy
from mathutils import Vector

RULES = """DANgine cave naming rules (docs/design/BLENDER.md)

AREA_<id>            top-level collection = one area; id uses a-z 0-9 _
PORTAL_<a>__<b>      one planar convex polygon: the opening between areas a and b
<name>_col           collision only, not drawn; must be closed (manifold)
dg_nocollide         custom property on a render mesh: no collision
dg_*                 custom properties on an AREA_ collection go to the engine
dg_tri_budget        scene or AREA_ collection property: triangle budget (default 20000)

Apply scale and rotation on meshes (Ctrl+A). Every mesh lives in an AREA_ collection.
Validate and export from the 3D View sidebar, tab DANgine.
"""

ROOM = 3.0  # half size of a room in x and y
HEIGHT = 3.0
TUNNEL_HALF_WIDTH = 1.0
TUNNEL_HEIGHT = 2.0
TUNNEL_LENGTH = 4.0  # between the two rooms; the portal sits in the middle
STEP = 1.0


class _Builder:
    """Quads with shared vertices (keyed by rounded position), so shells come out connected."""

    def __init__(self):
        self.bm = bmesh.new()
        self.verts = {}

    def vert(self, p):
        key = (round(p.x, 4), round(p.y, 4), round(p.z, 4))
        v = self.verts.get(key)
        if v is None:
            v = self.bm.verts.new(p)
            self.verts[key] = v
        return v

    def grid(self, origin, u, v, nu, nv, skip=None):
        """nu x nv quads from origin along u and v; each faces u x v."""
        for i in range(nu):
            for j in range(nv):
                p = origin + u * i + v * j
                centre = p + (u + v) * 0.5
                if skip and skip(centre):
                    continue
                self.bm.faces.new([self.vert(p), self.vert(p + u), self.vert(p + u + v), self.vert(p + v)])

    def box_inside(self, lo, hi, sides, skip=None):
        """Inward-facing walls of the box lo..hi; sides is a subset of {'-x','+x','-y','+y','-z','+z'}."""
        X, Y, Z = Vector((STEP, 0, 0)), Vector((0, STEP, 0)), Vector((0, 0, STEP))
        nx, ny, nz = (round((hi[k] - lo[k]) / STEP) for k in range(3))
        x0, y0, z0 = lo
        x1, y1, z1 = hi
        faces = {
            "-z": (Vector((x0, y0, z0)), X, Y, nx, ny),
            "+z": (Vector((x0, y0, z1)), Y, X, ny, nx),
            "-x": (Vector((x0, y0, z0)), Y, Z, ny, nz),
            "+x": (Vector((x1, y0, z0)), Z, Y, nz, ny),
            "-y": (Vector((x0, y0, z0)), Z, X, nz, nx),
            "+y": (Vector((x0, y1, z0)), X, Z, nx, nz),
        }
        for side in sides:
            origin, u, v, nu, nv = faces[side]
            self.grid(origin, u, v, nu, nv, skip)

    def finish(self, name, jitter_fn=None, seed=1):
        bm = self.bm
        if jitter_fn:
            rng = random.Random(seed)
            for v in bm.verts:
                amount = jitter_fn(v.co)
                if amount > 0:
                    v.co += Vector((rng.uniform(-1, 1), rng.uniform(-1, 1), rng.uniform(-1, 1))) * amount
        bm.normal_update()
        box_uvs(bm)
        me = bpy.data.meshes.new(name)
        bm.to_mesh(me)
        bm.free()
        return me


def box_uvs(bm, scale=0.5):
    """Box projection: each face takes UVs from the plane its normal points along (1 tile per 2 m)."""
    uv = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        axis = max(range(3), key=lambda k: abs(n[k]))
        a, b = [(1, 2), (0, 2), (0, 1)][axis]
        for loop in f.loops:
            loop[uv].uv = (loop.vert.co[a] * scale, loop.vert.co[b] * scale)


def room_with_tunnel(name, centre_x, side, seed):
    """A room centred at centre_x with half a tunnel leaving through its +x (side=1) or -x (side=-1) wall.

    The tunnel half ends, left open, at the portal plane x = portal_x(centre_x, side)."""
    b = _Builder()
    wall_x = centre_x + side * ROOM
    portal_x = centre_x + side * (ROOM + TUNNEL_LENGTH / 2)
    lo = Vector((centre_x - ROOM, -ROOM, 0.0))
    hi = Vector((centre_x + ROOM, ROOM, HEIGHT))
    hole_side, back_side = ("+x", "-x") if side > 0 else ("-x", "+x")

    def in_hole(c):
        return abs(c.x - wall_x) < 1e-4 and abs(c.y) < TUNNEL_HALF_WIDTH and c.z < TUNNEL_HEIGHT

    b.box_inside(lo, hi, ["-z", "+z", "-y", "+y", back_side])
    b.box_inside(lo, hi, [hole_side], skip=in_hole)
    t0, t1 = sorted((wall_x, portal_x))
    b.box_inside(Vector((t0, -TUNNEL_HALF_WIDTH, 0.0)), Vector((t1, TUNNEL_HALF_WIDTH, TUNNEL_HEIGHT)),
                 ["-z", "+z", "-y", "+y"])

    def jitter(co):
        if co.z < 0.01:
            return 0.0  # floors stay flat
        if (co.x - wall_x) * side > -0.01:
            return 0.0  # the tunnel and the wall around its mouth stay put
        if abs(co.x - wall_x) < 1.01 and abs(co.y) < TUNNEL_HALF_WIDTH + 1.01 and co.z < TUNNEL_HEIGHT + 1.01:
            return 0.0
        return 0.18

    return b.finish(name, jitter, seed)


def portal_x(centre_x, side):
    return centre_x + side * (ROOM + TUNNEL_LENGTH / 2)


def checker_image(name, size=16):
    """A small packed two-tone rock texture, generated in code."""
    img = bpy.data.images.new(name, size, size, alpha=False)
    px = []
    for y in range(size):
        for x in range(size):
            dark = ((x // 4) + (y // 4)) % 2
            noise = ((x * 7 + y * 13) % 5) * 0.02
            c = (0.30 if dark else 0.42) + noise
            px.extend((c, c * 0.92, c * 0.85, 1.0))
    img.pixels.foreach_set(px)
    img.pack()
    return img


def rock_material(name="cave_rock"):
    mat = bpy.data.materials.get(name)
    if mat is not None:
        return mat
    mat = bpy.data.materials.new(name)
    nt = mat.node_tree
    bsdf = next(n for n in nt.nodes if n.bl_idname == "ShaderNodeBsdfPrincipled")
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = checker_image(name)
    tex.interpolation = "Closest"  # nearest filtering: the pixel-art look
    tex.location = (bsdf.location.x - 320, bsdf.location.y)
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 1.0
    return mat


def _link(coll, name, me, mat=None):
    obj = bpy.data.objects.new(name, me)
    if mat is not None:
        me.materials.append(mat)
    coll.objects.link(obj)
    return obj


def box_mesh(name, lo, hi):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    size = hi - lo
    centre = (hi + lo) * 0.5
    for v in bm.verts:
        v.co = Vector((v.co.x * size.x, v.co.y * size.y, v.co.z * size.z)) + centre
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    return me


def portal_mesh(name, x):
    w, h = TUNNEL_HALF_WIDTH, TUNNEL_HEIGHT
    me = bpy.data.meshes.new(name)
    me.from_pydata([(x, -w, 0.0), (x, w, 0.0), (x, w, h), (x, -w, h)], [], [(0, 1, 2, 3)])
    return me


def set_metric(scene):
    us = scene.unit_settings
    us.system = "METRIC"
    us.scale_length = 1.0
    us.length_unit = "METERS"


def build_starter_cave(scene):
    """Adds AREA_start and AREA_hall (rooms, half a tunnel each), PORTAL_start__hall, start_floor_col and
    the 'DANgine rules' text. Returns {name: object}. Raises ValueError if the areas already exist."""
    for name in ("AREA_start", "AREA_hall"):
        if bpy.data.collections.get(name) is not None:
            raise ValueError(f"{name} already exists")
    set_metric(scene)
    mat = rock_material()
    start = bpy.data.collections.new("AREA_start")
    hall = bpy.data.collections.new("AREA_hall")
    scene.collection.children.link(start)
    scene.collection.children.link(hall)
    hall_x = 2 * ROOM + TUNNEL_LENGTH
    objs = {}
    objs["start_rock"] = _link(start, "start_rock", room_with_tunnel("start_rock", 0.0, 1, seed=1), mat)
    objs["hall_rock"] = _link(hall, "hall_rock", room_with_tunnel("hall_rock", hall_x, -1, seed=2), mat)
    px = portal_x(0.0, 1)
    objs["PORTAL_start__hall"] = _link(start, "PORTAL_start__hall", portal_mesh("PORTAL_start__hall", px))
    col = box_mesh("start_floor_col", Vector((-ROOM, -ROOM, -0.5)), Vector((px, ROOM, 0.0)))
    objs["start_floor_col"] = _link(start, "start_floor_col", col)
    objs["start_floor_col"].display_type = "WIRE"
    objs["PORTAL_start__hall"].display_type = "WIRE"
    text = bpy.data.texts.get("DANgine rules") or bpy.data.texts.new("DANgine rules")
    text.clear()
    text.write(RULES)
    return objs
