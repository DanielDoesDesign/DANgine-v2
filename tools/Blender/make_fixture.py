"""Builds the cave test fixture in code and exports it with the same code as the extension.

    blender -b --factory-startup --python-exit-code 1 --python tools/Blender/make_fixture.py -- \
        [--out <glb>] [--save-blend <path>] [--fault unapplied_scale|dup_name|bent_portal|orphan]

Two rooms joined by a tunnel, cut into AREA_start and AREA_hall by PORTAL_start__hall. start has a
start_floor_col collision mesh; hall collides with its render meshes and holds 'boulder' and 'boulder.001'
(exercises the deterministic rename, one warning). The rock texture is generated in code and embedded.
Without --fault it writes tests/data/cave_fixture.glb (+ .export.json). A --fault seeds one QC error and
writes to the system temp folder unless --out is given; the run then exits 1. Never check fault output in."""

import argparse
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import bmesh  # noqa: E402
import bpy  # noqa: E402

from dangine_blender import cave, export  # noqa: E402

FAULTS = ("unapplied_scale", "dup_name", "bent_portal", "orphan")


def boulder(coll, name, location, mat):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=0.6)
    cave.box_uvs(bm)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(mat)
    obj = bpy.data.objects.new(name, me)
    obj.location = location
    coll.objects.link(obj)
    return obj


def build(fault):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    objs = cave.build_starter_cave(scene)
    hall = bpy.data.collections["AREA_hall"]
    hall["dg_ambient"] = [0.20, 0.22, 0.30]
    mat = bpy.data.materials["cave_rock"]
    hall_x = 2 * cave.ROOM + cave.TUNNEL_LENGTH
    b1 = boulder(hall, "boulder", (hall_x + 1.5, 1.5, 0.5), mat)
    boulder(hall, "boulder.001", (hall_x + 1.5, -1.5, 0.5), mat)

    if fault == "unapplied_scale":
        b1.scale = (1.5, 1.5, 1.5)
    elif fault == "dup_name":
        dup = bpy.data.collections.new("AREA_hall.001")
        scene.collection.children.link(dup)
        dup.objects.link(bpy.data.objects.new("dup_rock", cave.box_mesh("dup_rock", *_unit_box(hall_x))))
    elif fault == "bent_portal":
        me = objs["PORTAL_start__hall"].data
        me.vertices[2].co.z += 0.5
        me.vertices[2].co.x += 0.5
    elif fault == "orphan":
        stray = bpy.data.objects.new("stray_rock", cave.box_mesh("stray_rock", *_unit_box(0.0)))
        scene.collection.objects.link(stray)
    return scene


def _unit_box(x):
    from mathutils import Vector
    return Vector((x - 0.5, -0.5, 0.0)), Vector((x + 0.5, 0.5, 1.0))


def snapshot():
    return (
        sorted(o.name for o in bpy.data.objects),
        sorted(c.name for c in bpy.data.collections),
        sorted(m.name for m in bpy.data.meshes),
        sorted(o.name for o in bpy.context.view_layer.objects if o.select_get()),
        {o.name: (o.parent.name if o.parent else None) for o in bpy.data.objects},
    )


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    parser = argparse.ArgumentParser(prog="make_fixture.py")
    parser.add_argument("--out", help="output .glb path")
    parser.add_argument("--save-blend", help="also save the built scene as this .blend")
    parser.add_argument("--fault", choices=FAULTS, help="seed one QC error")
    args = parser.parse_args(argv)

    if args.out:
        out = os.path.abspath(args.out)
    elif args.fault:
        out = os.path.join(tempfile.gettempdir(), "dangine_fixture", f"fault_{args.fault}.glb")
    else:
        out = os.path.normpath(os.path.join(HERE, "..", "..", "tests", "data", "cave_fixture.glb"))

    scene = build(args.fault)
    if args.save_blend:
        os.makedirs(os.path.dirname(os.path.abspath(args.save_blend)), exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath(args.save_blend), check_existing=False)

    before = snapshot()
    result = export.export_level(scene, out)
    print(result.qc.report_text())
    if snapshot() != before:
        print("FIXTURE FAILED: the export changed the scene")
        sys.exit(2)
    if not result.ok:
        print("QC FAILED: export blocked")
        sys.exit(1)
    print(f"Wrote {result.glb_path}")
    print("QC OK")


main()
