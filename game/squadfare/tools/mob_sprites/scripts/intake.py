"""Files a T-posed character's pieces in the parts library (Parts.blend, created when missing).

    blender -b --factory-startup --python scripts/intake.py -- <source.blend> <collection> <name>

The character in <collection> stands in a T-pose facing -Y, left = +X. Its parts are named by slot
(anything.Thigh.L, Chest, Head...; see kit.SLOTS) with each origin at its joint (Object > Set Origin).
Each becomes <Slot>.<name> in Parts.blend: moved to its joint, the left side kept (the right only when
there is no left, mirrored), limbs stretched to the rig's bone length, the chest anchored at its top
(the neck), the palette material. A piece of the same name is replaced. Ends with the library check.
"""
import os
import sys
import bpy
import bmesh
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit

FOLDER = os.path.dirname(HERE)
PARTS = os.path.join(FOLDER, "Parts.blend")


def open_library():
    if os.path.exists(PARTS):
        bpy.ops.wm.open_mainfile(filepath=PARTS)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.wm.save_as_mainfile(filepath=PARTS)  # so "//" paths resolve next to it
    root = bpy.data.collections.get("Parts")
    if root is None:
        root = bpy.data.collections.new("Parts")
        bpy.context.scene.collection.children.link(root)
    for slot in kit.SLOTS:
        if bpy.data.collections.get(slot) is None:
            root.children.link(bpy.data.collections.new(slot))
    return root


def load_character(src, coll_name):
    with bpy.data.libraries.load(src, link=False) as (data_from, data_to):
        if coll_name not in data_from.collections:
            raise SystemExit(f"no collection {coll_name!r} in {src}")
        data_to.collections = [coll_name]
    coll = data_to.collections[0]
    # in the scene for a moment, so the world matrices are evaluated (a file saved from a script may hold stale ones)
    bpy.context.scene.collection.children.link(coll)
    bpy.context.view_layer.update()
    parts = {}  # slot -> (object, mirrored)
    for ob in coll.all_objects:
        if ob.type != 'MESH':
            continue
        slot, side = kit.split_name(ob.name)
        if slot is None:
            print("SKIP>>", ob.name, "(no slot in its name)")
            continue
        paired = kit.SLOTS[slot][2]
        if paired and side == "R":
            parts.setdefault(slot, (ob, True))
        else:
            parts[slot] = (ob, False)
    return coll, parts


def joint_of(ob, mirrored):
    j = ob.matrix_world.translation.copy()
    if mirrored:
        j.x = -j.x
    return j


def file_piece(slot, ob, mirrored, parts, name, mat):
    axis_name, span, _ = kit.SLOTS[slot]
    joint = joint_of(ob, mirrored)
    m = Matrix.Translation(-joint)
    if mirrored:
        m = m @ Matrix.Scale(-1, 4, Vector((1, 0, 0)))
    m = m @ ob.matrix_world
    # limbs: stretch along the axis to the rig's bone length
    if span and slot in kit.CHILD and kit.CHILD[slot] in parts:
        cob, cmir = parts[kit.CHILD[slot]]
        src_span = (joint_of(cob, cmir) - joint).length
        if src_span > 1e-4:
            a = kit.AXES[axis_name]
            f = span / src_span
            stretch = Matrix.Identity(4)
            for i in range(3):
                for k in range(3):
                    stretch[i][k] += a[i] * a[k] * (f - 1)
            m = stretch @ m
    # the chest hangs from the neck: its origin moves to the head's joint (or its top)
    if slot == "Chest":
        if "Head" in parts:
            neck = joint_of(*parts["Head"]) - joint
        else:
            zs = [(ob.matrix_world @ v.co).z for v in ob.data.vertices]
            neck = Vector((0, 0, max(zs) - joint.z))
        m = Matrix.Translation(-neck) @ m

    full = f"{slot}.{name}"
    old = bpy.data.objects.get(full)
    if old:
        oldme = old.data
        bpy.data.objects.remove(old)
        if oldme.users == 0:
            bpy.data.meshes.remove(oldme)
    me = ob.data.copy()
    me.name = full
    me.transform(m)
    if mirrored:
        me.flip_normals()
    me.materials.clear()
    me.materials.append(mat)
    new = bpy.data.objects.new(full, me)
    new["slot"] = slot
    bpy.data.collections[slot].objects.link(new)
    return new


def layout():
    """Display only: a row per slot, the pieces side by side (the mesh data is what recipes use)."""
    for row, slot in enumerate(kit.SLOTS):
        obs = sorted(bpy.data.collections[slot].objects, key=lambda o: o.name)
        for i, o in enumerate(obs):
            o.location = (i * 2.5, -row * 2.5, 0)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    if len(argv) != 3:
        raise SystemExit(__doc__)
    src, coll_name, name = os.path.abspath(argv[0]), argv[1], argv[2]
    open_library()
    mat = kit.ensure_palette_material(bpy)
    coll, parts = load_character(src, coll_name)
    filed = [file_piece(slot, ob, mir, parts, name, mat).name for slot, (ob, mir) in parts.items()]
    # drop what the append brought in
    for ob in list(coll.all_objects):
        me = ob.data if ob.type == 'MESH' else None
        bpy.data.objects.remove(ob)
        if me is not None and me.users == 0:
            bpy.data.meshes.remove(me)
    bpy.data.collections.remove(coll)
    for m in list(bpy.data.materials):
        if m.users == 0:
            bpy.data.materials.remove(m)
    layout()
    bpy.ops.wm.save_mainfile()
    print("FILED>>", name, len(filed), sorted(filed))
    import check_parts
    sys.exit(1 if check_parts.report() else 0)


main()
