"""Rigs a mob from library pieces onto MobRig and saves it as mobs/<Name>.blend.

    blender -b MobRig.blend --python scripts/assemble.py -- <Name> [Slot=Piece ...]

Each slot takes the piece <Slot>.<Name> from Parts.blend unless given (Head=Scout takes Head.Scout). A
piece goes onto its bone in the rig's rest pose (limbs along the bone, turned to the rig's facing, the
right side mirrored) and is parented to that bone, as the player's parts are. The player's own meshes
are hidden. MobRig.blend is not changed.
"""
import os
import sys
import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit

FOLDER = os.path.dirname(HERE)
PARTS = os.path.join(FOLDER, "Parts.blend")
OUT_DIR = os.path.join(FOLDER, "mobs")

# slot -> bone (".{side}" filled for paired slots)
BONES = {"Head": "HeadBone", "Chest": "ChestBone", "Groin": "COG",
         "UpperArm": "UpperArmBone.{side}", "ForeArm": "ForeArmBone.{side}", "Hand": "HandBone.{side}",
         "Thigh": "DEF_ThighBone.{side}", "Shin": "DEF_ShinBone.{side}", "Foot": "DEF_FootBone.{side}"}
PLAYER_COLLECTIONS = ("Body", "Legs", "Head")
FORWARD = Vector((1, -1, 0)).normalized()   # MobRig faces as the player's legs
UP = Vector((0, 0, 1))


def frame(a, b):
    """An orthonormal 3x3 from a main axis and a second direction (made perpendicular)."""
    a = a.normalized()
    b = (b - a * a.dot(b)).normalized()
    return Matrix((a, b, a.cross(b))).transposed()


def load_pieces(names):
    with bpy.data.libraries.load(PARTS, link=False) as (data_from, data_to):
        missing = [n for n in names if n not in data_from.objects]
        if missing:
            raise SystemExit(f"not in Parts.blend: {missing}")
        data_to.objects = list(names)
    return {o.name: o for o in data_to.objects}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    if not argv:
        raise SystemExit(__doc__)
    name = argv[0]
    choice = {slot: name for slot in kit.SLOTS}
    for a in argv[1:]:
        slot, piece = a.split("=")
        choice[slot] = piece
    pieces = load_pieces([f"{s}.{p}" for s, p in choice.items()])

    rig = bpy.data.objects["MobRig"]
    rig.data.pose_position = 'REST'
    bpy.context.view_layer.update()
    for c in PLAYER_COLLECTIONS:
        coll = bpy.data.collections.get(c)
        if coll:
            coll.hide_render = True
            coll.hide_viewport = True
    coll = bpy.data.collections.new("Mob_" + name)
    bpy.context.scene.collection.children.link(coll)

    def bone_world(bname):
        b = rig.data.bones[bname]
        return rig.matrix_world @ b.head_local, rig.matrix_world @ b.tail_local

    hip_z = bone_world("DEF_ThighBone.L")[0].z
    for slot, pname in choice.items():
        src = pieces[f"{slot}.{pname}"]
        axis_name, _, paired = kit.SLOTS[slot]
        for side in (("L", "R") if paired else (None,)):
            me = src.data.copy()
            axis = kit.AXES[axis_name].copy()
            if side == "R":
                me.transform(Matrix.Scale(-1, 4, Vector((1, 0, 0))))
                me.flip_normals()
                axis.x = -axis.x
            bname = BONES[slot].format(side=side)
            head, tail = bone_world(bname)
            # the piece's frame (its axis, its front -Y) onto the bone's (along the bone, the rig's forward)
            if slot in ("Head", "Chest", "Groin"):
                world = frame(UP, FORWARD)
                canon = frame(axis, Vector((0, -1, 0)))
            elif slot == "Foot":
                world = frame(tail - head, UP)
                canon = frame(axis, Vector((0, 0, 1)))
            else:
                world = frame(tail - head, FORWARD)
                canon = frame(axis, Vector((0, -1, 0)))
            rot = world @ canon.transposed()
            if slot == "Chest":
                at = tail                      # the chest hangs from the neck
            elif slot == "Groin":
                at = Vector((head.x, head.y, hip_z))
            else:
                at = head
            ob = bpy.data.objects.new(f"{name}.{slot}" + (f".{side}" if side else ""), me)
            coll.objects.link(ob)
            ob.parent = rig
            ob.parent_type = 'BONE'
            ob.parent_bone = bname
            ob.matrix_world = Matrix.Translation(at) @ rot.to_4x4()
    for o in list(pieces.values()):
        bpy.data.objects.remove(o)
    rig.data.pose_position = 'POSE'
    bpy.context.view_layer.update()
    os.makedirs(OUT_DIR, exist_ok=True)
    out = os.path.join(OUT_DIR, name + ".blend")
    bpy.ops.wm.save_as_mainfile(filepath=out, relative_remap=True)
    print("MOB>>", out, len(coll.objects), "parts")


main()
