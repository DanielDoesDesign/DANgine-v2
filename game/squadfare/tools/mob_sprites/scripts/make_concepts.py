"""Builds the concept characters (T-posed, one object per part, origin at its joint) into Concepts.blend.

    blender -b Concepts.blend --python scripts/make_concepts.py

Each character is a collection Mob_<Name> with an empty <Name> as its root. Parts are 8-sided lofts like
the player's limbs (kit.loft). intake.py then files their pieces in Parts.blend.
"""
import os
import sys
import bpy
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from kit import Mesh, loft, box, ensure_palette_material, inward_faces


def make_part(name, root, joint, build_fn, mirror, mat, coll):
    m = Mesh(mirror)
    build_fn(m)
    m.bm.normal_update()
    bad = inward_faces(m.bm)
    if bad:
        print("INWARD>>", name, bad)
    me = bpy.data.meshes.new(name)
    m.bm.to_mesh(me)
    m.bm.free()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    coll.objects.link(ob)
    ob.parent = root
    ob.location = (-joint[0], joint[1], joint[2]) if mirror else joint
    return ob


def build(mob, x, spec, mat, parent_coll):
    coll = bpy.data.collections.new("Mob_" + mob)
    parent_coll.children.link(coll)
    root = bpy.data.objects.new(mob, None)
    root.empty_display_type = 'PLAIN_AXES'
    root.location = (x, 0, 0)
    coll.objects.link(root)
    for part, (joint, fn, paired) in spec.items():
        if paired:
            make_part(f"{mob}.{part}.L", root, joint, fn, False, mat, coll)
            make_part(f"{mob}.{part}.R", root, joint, fn, True, mat, coll)
        else:
            make_part(f"{mob}.{part}", root, joint, fn, False, mat, coll)


# Facet index k on an 8-sided ring (u, v frame; angle 22.5 + 45k): for "-Z"/"+Z" parts u = X, v = Y,
# so k = 5, 6 face front (-Y); for "+X" parts u = Y, v = Z, so k = 1, 2 face up and k = 3, 4 face front.
FRONT_Z = (5, 6)

# ---------------------------------------------------------------- the grunt: the player's build, hunched, in rags
def grunt():
    skin = ("92a984", "547e64", "374e4a"); rag = ("676633", "4c3e24", "2e222f")
    pants = ("484a77", "323353", "2e222f"); boot = ("7f708a", "3e3546", "2e222f")
    belt = ("966c6c", "45293f")
    eye = "e83b3b"; mouth = "2e222f"
    return {
        "Thigh": ((0.3, 0, 1.62), lambda m: loft(m, "-Z", [
            (0.0, 0.25, 0.24), (0.22, 0.28, 0.27), (0.5, 0.26, 0.25), (0.72, 0.21, 0.21)],
            [pants, pants, pants]), True),
        "Shin": ((0.3, 0, 0.98), lambda m: loft(m, "-Z", [
            (0.0, 0.21, 0.22, 0, -0.02), (0.14, 0.23, 0.25, 0, -0.03), (0.38, 0.2, 0.22, 0, 0.02),
            (0.62, 0.16, 0.16), (0.72, 0.17, 0.17)],
            [skin, pants, pants, rag]), True),                    # torn knee, rag-wrapped ankle
        "Foot": ((0.3, 0, 0.26), lambda m: loft(m, "-Y", [
            (-0.18, 0.15, 0.12, 0, -0.08), (0.05, 0.19, 0.14, 0, -0.12), (0.32, 0.18, 0.1, 0, -0.16),
            (0.5, 0.15, 0.07, 0, -0.18)],
            [boot, boot, boot], cap0=0.04, cap1=0.06), True),
        "Groin": ((0, 0, 1.5), lambda m: loft(m, "+Z", [
            (-0.28, 0.4, 0.25), (-0.1, 0.5, 0.3), (0.12, 0.5, 0.3), (0.26, 0.46, 0.28)],
            [pants, belt, rag], cap0=0.04, cap1=0.03), False),
        # hunched: the upper rings slide forward; a tear in the shirt shows skin
        "Chest": ((0, 0, 2.0), lambda m: loft(m, "+Z", [
            (0.1, 0.44, 0.3), (0.45, 0.5, 0.34, 0, -0.06), (0.85, 0.6, 0.38, 0, -0.16),
            (1.2, 0.62, 0.34, 0, -0.26), (1.42, 0.4, 0.26, 0, -0.32)],
            [rag, rag, rag, rag], cap0=0.05, cap1=0.05,
            patches={(1, 5): skin[0], (2, 5): skin[0], (1, 4): skin[1]}), False),
        "Head": ((0, -0.3, 3.4), lambda m: (
            loft(m, "+Z", [
                (0.0, 0.22, 0.22), (0.16, 0.4, 0.42, 0, -0.12), (0.45, 0.46, 0.46, 0, -0.16),
                (0.78, 0.44, 0.43, 0, -0.12), (0.98, 0.3, 0.3, 0, -0.08)],
                [skin, skin, skin, skin], cap0=0.03, cap1=0.06,
                patches={(0, 5): mouth, (0, 6): mouth}),
            box(m, (-0.16, -0.6, 0.6), (0.14, 0.06, 0.1), eye),
            box(m, (0.16, -0.6, 0.6), (0.14, 0.06, 0.1), eye)), False),
        "UpperArm": ((0.68, -0.15, 3.3), lambda m: loft(m, "+X", [
            (0.0, 0.22, 0.23), (0.28, 0.24, 0.25), (0.55, 0.21, 0.22), (0.8, 0.18, 0.18)],
            [rag, rag, skin]), True),                              # sleeve torn off at the elbow
        "ForeArm": ((1.48, -0.15, 3.3), lambda m: loft(m, "+X", [
            (0.0, 0.17, 0.17), (0.18, 0.2, 0.19), (0.45, 0.17, 0.16), (0.66, 0.14, 0.13)],
            [skin, skin, skin]), True),
        "Hand": ((2.16, -0.15, 3.3), lambda m: loft(m, "+X", [
            (0.0, 0.12, 0.11), (0.14, 0.17, 0.12), (0.3, 0.15, 0.08)],
            [skin, skin], cap0=0.03, cap1=0.07), True),
    }

# ---------------------------------------------------------------- the scout: thin, long-limbed, hooded
def scout():
    skin = ("c7dcd0", "9babb2", "625565"); wrap = ("905ea9", "6b3e75", "45293f")
    pants = ("753c54", "45293f", "2e222f"); foot = ("7f708a", "625565", "3e3546")
    eye = "30e1b9"
    return {
        "Thigh": ((0.22, 0, 1.95), lambda m: loft(m, "-Z", [
            (0.0, 0.18, 0.18), (0.25, 0.19, 0.19), (0.6, 0.16, 0.16), (0.84, 0.13, 0.13)],
            [pants, pants, wrap]), True),
        "Shin": ((0.22, 0, 1.11), lambda m: loft(m, "-Z", [
            (0.0, 0.13, 0.14), (0.25, 0.15, 0.16, 0, 0.02), (0.6, 0.11, 0.11), (0.9, 0.09, 0.09)],
            [skin, skin, wrap]), True),                            # bare shins, wrapped ankles
        "Foot": ((0.22, 0, 0.21), lambda m: loft(m, "-Y", [
            (-0.12, 0.1, 0.09, 0, -0.06), (0.05, 0.13, 0.1, 0, -0.09), (0.3, 0.12, 0.07, 0, -0.13),
            (0.44, 0.08, 0.05, 0, -0.15)],
            [foot, foot, skin], cap0=0.03, cap1=0.06), True),     # bare toes
        "Groin": ((0, 0, 1.85), lambda m: loft(m, "+Z", [
            (-0.22, 0.3, 0.2), (-0.05, 0.37, 0.23), (0.18, 0.34, 0.21)],
            [pants, wrap], cap0=0.03, cap1=0.03), False),
        "Chest": ((0, 0, 2.15), lambda m: loft(m, "+Z", [
            (0.05, 0.3, 0.2), (0.4, 0.33, 0.22), (0.8, 0.42, 0.25, 0, -0.04), (1.1, 0.46, 0.24, 0, -0.06),
            (1.28, 0.26, 0.18, 0, -0.06)],
            [wrap, wrap, wrap, wrap], cap0=0.04, cap1=0.04,
            patches={(1, 6): skin[0]}), False),                    # a gap in the wraps
        "Head": ((0, -0.05, 3.4), lambda m: (
            loft(m, "+Z", [                                        # the face
                (0.0, 0.14, 0.14), (0.12, 0.27, 0.28, 0, -0.06), (0.4, 0.3, 0.3, 0, -0.08),
                (0.6, 0.26, 0.26, 0, -0.06)],
                [skin, skin, skin], cap0=0.02, cap1=0.03),
            loft(m, "+Z", [                                        # the hood, open at the front
                (0.08, 0.33, 0.33, 0, 0.05), (0.4, 0.37, 0.36, 0, 0.06), (0.72, 0.32, 0.31, 0, 0.08),
                (0.95, 0.16, 0.15, 0, 0.14), (1.15, 0.04, 0.04, 0, 0.24)],
                [("905ea9", "6b3e75", "45293f")] * 4, cap0=0.02, cap1=0.02),
            box(m, (-0.1, -0.36, 0.38), (0.1, 0.06, 0.07), eye),
            box(m, (0.1, -0.36, 0.38), (0.1, 0.06, 0.07), eye)), False),
        "UpperArm": ((0.48, 0, 3.15), lambda m: loft(m, "+X", [
            (0.0, 0.15, 0.15), (0.3, 0.16, 0.16), (0.65, 0.13, 0.13), (0.92, 0.11, 0.11)],
            [wrap, wrap, wrap]), True),
        "ForeArm": ((1.4, 0, 3.15), lambda m: loft(m, "+X", [
            (0.0, 0.11, 0.11), (0.25, 0.13, 0.12), (0.6, 0.1, 0.09), (0.84, 0.08, 0.08)],
            [skin, skin, wrap]), True),                            # wrapped wrists
        "Hand": ((2.24, 0, 3.15), lambda m: loft(m, "+X", [
            (0.0, 0.08, 0.07), (0.12, 0.12, 0.06), (0.32, 0.11, 0.04), (0.42, 0.05, 0.03)],
            [skin, skin, skin], cap0=0.02, cap1=0.05), True),     # long claw fingers
    }

# ---------------------------------------------------------------- the brute: wide, heavy arms, short legs
def brute():
    skin = ("547e64", "374e4a", "313638"); pants = ("6e2727", "45293f", "2e222f")
    strap = ("b33831", "9e4539", "6e2727"); boot = ("7f708a", "3e3546", "2e222f")
    pad = ("c7dcd0", "9babb2", "625565"); eye = "f9c22b"; mouth = "2e222f"
    return {
        "Thigh": ((0.45, 0, 1.25), lambda m: loft(m, "-Z", [
            (0.0, 0.34, 0.34), (0.2, 0.37, 0.36), (0.42, 0.33, 0.33), (0.56, 0.28, 0.28)],
            [pants, pants, pants]), True),
        "Shin": ((0.45, 0, 0.72), lambda m: loft(m, "-Z", [
            (0.0, 0.27, 0.29, 0, -0.02), (0.14, 0.3, 0.32), (0.3, 0.29, 0.3), (0.44, 0.31, 0.31)],
            [strap, pants, boot]), True),                          # strapped knee, boot tops
        "Foot": ((0.45, 0, 0.28), lambda m: loft(m, "-Y", [
            (-0.25, 0.26, 0.17, 0, -0.1), (0.05, 0.3, 0.19, 0, -0.12), (0.4, 0.27, 0.13, 0, -0.16),
            (0.6, 0.22, 0.1, 0, -0.18)],
            [boot, boot, boot], cap0=0.04, cap1=0.06), True),
        "Groin": ((0, 0, 1.2), lambda m: loft(m, "+Z", [
            (-0.26, 0.62, 0.38), (-0.08, 0.76, 0.45), (0.14, 0.74, 0.44), (0.28, 0.68, 0.4)],
            [pants, strap, strap], cap0=0.04, cap1=0.03), False),
        # a barrel chest leaning forward, a strap across it
        "Chest": ((0, 0, 1.45), lambda m: loft(m, "+Z", [
            (0.1, 0.66, 0.44), (0.5, 0.82, 0.52, 0, -0.06), (1.0, 0.98, 0.58, 0, -0.14),
            (1.45, 0.96, 0.52, 0, -0.2), (1.7, 0.6, 0.38, 0, -0.24)],
            [skin, skin, skin, skin], cap0=0.05, cap1=0.05,
            patches={(1, 6): strap[0], (2, 5): strap[0], (3, 4): strap[1],
                     (1, 1): strap[1], (2, 2): strap[1]}), False),
        "Head": ((0, -0.45, 3.0), lambda m: (
            loft(m, "+Z", [
                (0.0, 0.26, 0.26), (0.12, 0.36, 0.38, 0, -0.1), (0.38, 0.36, 0.36, 0, -0.12),
                (0.6, 0.3, 0.3, 0, -0.08)],
                [skin, skin, skin], cap0=0.02, cap1=0.05,
                patches={(0, 5): mouth, (0, 6): mouth}),
            box(m, (-0.13, -0.5, 0.36), (0.11, 0.06, 0.08), eye),
            box(m, (0.13, -0.5, 0.36), (0.11, 0.06, 0.08), eye)), False),
        "UpperArm": ((1.0, -0.1, 2.85), lambda m: (
            loft(m, "+X", [
                (0.0, 0.34, 0.36), (0.3, 0.4, 0.42), (0.62, 0.35, 0.36), (0.86, 0.3, 0.3)],
                [skin, skin, skin]),
            loft(m, "+X", [                                        # shoulder pad
                (-0.15, 0.38, 0.2, 0, 0.3), (0.15, 0.48, 0.26, 0, 0.34), (0.45, 0.42, 0.2, 0, 0.3)],
                [pad, pad], cap0=0.03, cap1=0.03)), True),
        "ForeArm": ((1.86, -0.1, 2.85), lambda m: loft(m, "+X", [
            (0.0, 0.3, 0.3), (0.2, 0.42, 0.42), (0.5, 0.44, 0.44), (0.75, 0.36, 0.36), (0.88, 0.32, 0.32)],
            [skin, strap, skin, strap]), True),                    # strapped forearms
        "Hand": ((2.74, -0.1, 2.85), lambda m: loft(m, "+X", [
            (0.0, 0.26, 0.26), (0.18, 0.33, 0.3), (0.42, 0.3, 0.27)],
            [skin, skin], cap0=0.03, cap1=0.07), True),           # big fists
    }

# ---------------------------------------------------------------- run
mat = ensure_palette_material(bpy, "Material")

old = bpy.data.collections.get("Mobs")
if old:
    for o in list(old.all_objects):
        me = o.data if o.type == 'MESH' else None
        bpy.data.objects.remove(o)
        if me and me.users == 0:
            bpy.data.meshes.remove(me)
    for c in list(old.children_recursive):
        bpy.data.collections.remove(c)
    bpy.data.collections.remove(old)
mobs = bpy.data.collections.new("Mobs")
bpy.context.scene.collection.children.link(mobs)

build("Grunt", 4.5, grunt(), mat, mobs)
build("Scout", 9.0, scout(), mat, mobs)
build("Brute", 14.5, brute(), mat, mobs)

bpy.ops.wm.save_mainfile()
print("BUILT>>", len(list(mobs.all_objects)))
