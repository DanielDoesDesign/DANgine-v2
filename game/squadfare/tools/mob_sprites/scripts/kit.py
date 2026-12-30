"""Shared by the mob_sprites scripts: the palette, the slots and the rig's proportions, the loft builder.

The library's rule for every piece (Parts.blend):
- one object per piece, named <Slot>.<Name>, in the collection of its slot;
- its origin at its joint; limbs along their T-pose axis (legs -Z, arms +X, feet -Y), facing -Y, left
  side only (the right is the mirror);
- limbs stretched to the rig's bone length, so any piece fits any mob;
- every face UV'd inside one cell of the palette, the material the palette (flat colours, no lighting).
"""
import math
import os
import bmesh
from mathutils import Vector

PALETTE_FILE = "resurrect-64-1024.png"
CELL_W, CELL_H = 64, 128  # pixels per palette cell in the 1024 x 1024 image

# palette cell lower-left corners (pixels, Blender's bottom-left origin)
CELLS = {
 "2e222f": (192, 0), "694f62": (256, 0), "6e2727": (320, 0), "ae2334": (384, 0), "7a3045": (448, 0),
 "4c3e24": (512, 0), "165a4c": (576, 0), "313638": (640, 0), "0b5e65": (704, 0), "323353": (768, 0),
 "45293f": (832, 0), "753c54": (896, 0), "831c5d": (960, 0),
 "3e3546": (192, 128), "7f708a": (256, 128), "b33831": (320, 128), "e83b3b": (384, 128),
 "9e4539": (448, 128), "676633": (512, 128), "239063": (576, 128), "374e4a": (640, 128),
 "0b8a8f": (704, 128), "484a77": (768, 128), "6b3e75": (832, 128), "a24b6f": (896, 128), "c32454": (960, 128),
 "625565": (192, 256), "9babb2": (256, 256), "ea4f36": (320, 256), "fb6b1d": (384, 256), "cd683d": (448, 256),
 "a2a947": (512, 256), "1ebc73": (576, 256), "547e64": (640, 256), "0eaf9b": (704, 256), "4d65b4": (768, 256),
 "905ea9": (832, 256), "cf657f": (896, 256), "f04f78": (960, 256),
 "966c6c": (192, 384), "c7dcd0": (256, 384), "f57d4a": (320, 384), "f79617": (384, 384), "e6904e": (448, 384),
 "d5e04b": (512, 384), "91db69": (576, 384), "92a984": (640, 384), "30e1b9": (704, 384), "4d9be6": (768, 384),
 "a884f3": (832, 384), "ed8099": (896, 384), "f68181": (960, 384),
 "ab947a": (192, 512), "ffffff": (256, 512), "f9c22b": (384, 512), "fbb954": (448, 512), "fbff86": (512, 512),
 "cddf6c": (576, 512), "b2ba90": (640, 512), "8ff8e2": (704, 512), "8fd3ff": (768, 512), "eaaded": (832, 512),
 "fca790": (960, 512), "fdcbb0": (960, 640),
}

X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))

# The rig in a T-pose, facing -Y, left = +X (from the player rig's rest pose, Rig.blend).
RIG = {
    "cog": Vector((0.0, 0.0, 1.247)),          # 2.LegArmature COG: the groin's anchor
    "hip": Vector((0.369, -0.068, 1.389)),     # DEF_ThighBone.L head
    "shoulder": Vector((0.668, -0.122, 3.518)),  # UpperArmBone.L head
    "neck": Vector((0.0, 0.0, 3.763)),         # ChestBone tail: the chest's top and the head's anchor
}

# slot -> (axis, rig span or None, paired). A limb with a span is stretched along its axis to that length
# (its span in the source: the distance from its joint to the next part's joint).
SLOTS = {
    "Head": ("+Z", None, False),
    "Chest": ("+Z", None, False),
    "Groin": ("+Z", None, False),
    "UpperArm": ("+X", 0.985, True),
    "ForeArm": ("+X", 0.632, True),
    "Hand": ("+X", None, True),
    "Thigh": ("-Z", 0.664, True),
    "Shin": ("-Z", 0.654, True),
    "Foot": ("-Y", None, True),
}
# the part whose joint ends each stretched limb
CHILD = {"UpperArm": "ForeArm", "ForeArm": "Hand", "Thigh": "Shin", "Shin": "Foot"}
AXES = {"-Z": -Z, "+Z": Z, "+X": X, "-Y": -Y}


def uv_square(hexc):
    x0, y0 = CELLS[hexc]
    cx, cy = (x0 + CELL_W / 2) / 1024.0, (y0 + CELL_H / 2) / 1024.0
    d = 12 / 1024.0
    return [(cx - d, cy - d), (cx + d, cy - d), (cx + d, cy + d), (cx - d, cy + d)]


def ensure_palette_material(bpy, name="Palette"):
    """The palette straight into the output, sampled nearest: flat colours, as the player's material."""
    img = bpy.data.images.get(PALETTE_FILE)
    if img is None:
        img = bpy.data.images.load("//" + PALETTE_FILE)
    img.filepath = "//" + PALETTE_FILE
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        tex.interpolation = 'Closest'
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        out.location = (300, 0)
        nt.links.new(tex.outputs["Color"], out.inputs["Surface"])
    return mat


def split_name(name):
    """'Grunt.UpperArm.L' -> ('UpperArm', 'L'); 'Chest' -> ('Chest', None); unknown -> (None, None)."""
    parts = name.split(".")
    side = None
    if parts and parts[-1] in ("L", "R"):
        side = parts.pop()
    for p in reversed(parts):
        base = p.rstrip("0123456789")
        if base in SLOTS:
            return base, side
    return None, None


# ------------------------------------------------------------------ the loft builder (make_concepts.py)
LIGHT = Vector((0.0, -0.75, 0.66)).normalized()   # front and top lit; symmetric in X so L and R match
FRAMES = {"-Z": (-Z, X, Y), "+Z": (Z, X, Y), "+X": (X, Y, Z), "-Y": (-Y, X, Z)}


def paint(f, uvl, hexc):
    sq = uv_square(hexc)
    for li, loop in enumerate(f.loops):
        loop[uvl].uv = sq[li % 4]


def shade(normal, band):
    """band = (light, dark[, darkest]): front/top light, back dark, underside darkest."""
    d = normal.dot(LIGHT)
    if d > 0.12:
        return band[0]
    if len(band) > 2 and d < -0.6:
        return band[2]
    return band[1]


class Mesh:
    def __init__(self, mirror):
        self.bm = bmesh.new()
        self.uvl = self.bm.loops.layers.uv.new("UVMap")
        self.mirror = mirror

    def v(self, p):
        p = Vector(p)
        if self.mirror:
            p.x = -p.x
        return self.bm.verts.new(p)

    def f(self, vs, band=None, colour=None):
        if self.mirror:
            vs = list(reversed(vs))
        face = self.bm.faces.new(vs)
        face.normal_update()
        n = face.normal.copy()
        if self.mirror:
            n.x = -n.x  # shade as the unmirrored side would, so both sides match
        paint(face, self.uvl, colour if colour else shade(n, band))
        return face


def loft(m, axis, rings, bands, cap0=0.06, cap1=0.06, sides=8, patches=None, base=(0, 0, 0)):
    """An 8-sided loft like the player's limbs. rings: (t, ru, rv[, ou, ov]) along the axis; bands: one
    (light, dark[, darkest]) per ring gap (the end caps take the nearest); patches: {(gap, side): colour}
    for single facets (tears, buckles, a mouth)."""
    al, u, v = FRAMES[axis]
    base = Vector(base)
    loops = []
    for r in rings:
        t, ru, rv = r[0], r[1], r[2]
        ou = r[3] if len(r) > 3 else 0.0
        ov = r[4] if len(r) > 4 else 0.0
        c = base + al * t + u * ou + v * ov
        ring = []
        for k in range(sides):
            a = 2 * math.pi * k / sides + math.pi / sides
            ring.append(m.v(c + u * (math.cos(a) * ru) + v * (math.sin(a) * rv)))
        loops.append((ring, c))
    # a left-handed frame (u x v against the axis) winds the faces inward: reverse them
    flip = u.cross(v).dot(al) < 0

    def face(vs, band, col=None):
        m.f(list(reversed(vs)) if flip else vs, band, col)

    for g in range(len(loops) - 1):
        r0, r1 = loops[g][0], loops[g + 1][0]
        for k in range(sides):
            k1 = (k + 1) % sides
            col = patches.get((g, k)) if patches else None
            face([r0[k], r0[k1], r1[k1], r1[k]], bands[g], col)
    p0 = m.v(loops[0][1] - al * cap0)   # rounded ends: a pole just past each end ring
    p1 = m.v(loops[-1][1] + al * cap1)
    r0, r1 = loops[0][0], loops[-1][0]
    for k in range(sides):
        k1 = (k + 1) % sides
        face([r0[k1], r0[k], p0], bands[0])
        face([r1[k], r1[k1], p1], bands[-1])


def box(m, c, s, colour):
    cx, cy, cz = c
    sx, sy, sz = s[0] / 2, s[1] / 2, s[2] / 2
    vs = [m.v((cx + x * sx, cy + y * sy, cz + z * sz))
          for z in (-1, 1) for (x, y) in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    b0, b1, b2, b3, t0, t1, t2, t3 = vs
    for q in ((b3, b2, b1, b0), (t0, t1, t2, t3), (b0, b1, t1, t0), (b2, b3, t3, t2),
              (b1, b2, t2, t1), (b3, b0, t0, t3)):
        m.f(list(q), colour=colour)


# ------------------------------------------------------------------ checks (intake.py, check_parts.py)
def inward_faces(bm):
    """Faces Blender's outward recalculation would turn round."""
    chk = bm.copy()
    before = [f.normal.copy() for f in chk.faces]
    bmesh.ops.recalc_face_normals(chk, faces=chk.faces)
    bad = sum(1 for f, n in zip(chk.faces, before) if f.normal.dot(n) < 0)
    chk.free()
    return bad


def off_palette_faces(me):
    """Faces whose UVs are not all inside one palette cell."""
    uvl = me.uv_layers.active
    if uvl is None:
        return len(me.polygons)
    bad = 0
    for p in me.polygons:
        cells = set()
        for li in p.loop_indices:
            u, v = uvl.data[li].uv
            cells.add((int(u * 1024) // CELL_W, int(v * 1024) // CELL_H))
        if len(cells) != 1:
            bad += 1
            continue
        cx, cy = cells.pop()
        if (cx * CELL_W, cy * CELL_H) not in CELLS.values():
            bad += 1
    return bad


# ---- The frame check (render_sheet.py, tools/vehicles/render_vehicle_sheet.py) ----

def frame_ok(path):
    """A good frame: a transparent background round some body, every pixel either clear or solid (the
    palette is flat, unfiltered). Bad: missing, empty, mostly solid (a black or smeared frame), or soft."""
    if not os.path.exists(path):
        return False
    try:
        import bpy
        import numpy as np
        im = bpy.data.images.load(path)
        a = np.array(im.pixels[:], dtype=np.float32)[3::4]
        bpy.data.images.remove(im)
    except RuntimeError:
        return False
    solid = int((a > 0.5).sum())
    soft = int(((a > 0.02) & (a < 0.98)).sum())
    return 0 < solid < a.size // 2 and soft < a.size // 20
