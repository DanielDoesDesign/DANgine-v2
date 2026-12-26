"""QC rules and the extension's operators, in one headless Blender run.

    blender -b --factory-startup --python-exit-code 1 --python test_qc_rules.py -- <scratch folder>

Each case builds the starter cave, breaks one rule and expects that QC code. Then the extension is
registered and New cave / Validate / Export to DANgine run as operators. Exit code 1 on any failure."""

import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))

import bpy  # noqa: E402
from mathutils import Vector  # noqa: E402

import dangine_blender  # noqa: E402
from dangine_blender import cave, export, naming, qc  # noqa: E402

failures = []


def check(cond, what):
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures.append(what)


def fresh():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    return cave.build_starter_cave(bpy.context.scene)


def codes(severity):
    r = qc.validate(bpy.context.scene, bpy.context.view_layer)
    return {i.code for i in r.issues if i.severity == severity}, r


def expect(name, mutate, code, severity="error"):
    objs = fresh()
    mutate(objs)
    found, r = codes(severity)
    check(code in found, f"{name}: {severity} '{code}'" + ("" if code in found else f" (got: {r.report_text()})"))


def concave_portal(o):
    me = o["PORTAL_start__hall"].data
    me.clear_geometry()
    x = cave.portal_x(0.0, 1)
    me.from_pydata([(x, -1, 0), (x, 1, 0), (x, 1, 2), (x, 0, 0.5), (x, -1, 2)], [], [(0, 1, 2, 3, 4)])


def far_portal(o):
    o["PORTAL_start__hall"].location.z = 5.0


def unknown_area(o):
    o["PORTAL_start__hall"].name = "PORTAL_start__nowhere"


def open_col(o):
    me = o["start_floor_col"].data
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    bm.faces.remove(bm.faces[0])
    bm.to_mesh(me)
    bm.free()


def missing_texture(o):
    img = bpy.data.images["cave_rock"]
    img.unpack(method="REMOVE")
    img.source = "FILE"
    img.filepath = "//does_not_exist.png"


def rotated(o):
    o["hall_rock"].rotation_euler.z = 0.3


def flipped(o):
    me = o["hall_rock"].data
    me.polygons[0].flip()


def ngon(o):
    m = bpy.data.meshes.new("pent")
    m.from_pydata([(0, 0, 1), (0.5, 0, 1), (0.7, 0.4, 1), (0.25, 0.7, 1), (-0.2, 0.4, 1)], [], [(0, 1, 2, 3, 4)])
    ob = bpy.data.objects.new("pent", m)
    bpy.data.collections["AREA_start"].objects.link(ob)


def budget(o):
    bpy.context.scene["dg_tri_budget"] = 100


def scaled(o):
    o["hall_rock"].scale = (1.5, 1.5, 1.5)


def dup_area(o):
    dup = bpy.data.collections.new("AREA_hall.001")
    bpy.context.scene.collection.children.link(dup)
    m = bpy.data.meshes.new("dup_rock")
    m.from_pydata([(30, 0, 0), (31, 0, 0), (31, 1, 0)], [], [(0, 1, 2)])
    dup.objects.link(bpy.data.objects.new("dup_rock", m))


def bent_portal(o):
    me = o["PORTAL_start__hall"].data
    me.vertices[2].co.z += 0.5
    me.vertices[2].co.x += 0.5


def bad_id(o):
    bpy.data.collections["AREA_hall"].name = "AREA_Hall"


def nested(o):
    sub = bpy.data.collections.new("AREA_inner")
    bpy.data.collections["AREA_start"].children.link(sub)


def main():
    scratch = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else os.path.join(os.getcwd(), "bl-test")
    os.makedirs(scratch, exist_ok=True)

    fresh()
    found, r = codes("error")
    check(r.ok and not r.warnings, "starter cave passes QC with no warnings" + ("" if r.ok and not r.warnings else ": " + r.report_text()))

    expect("concave portal", concave_portal, "portal_convex")
    expect("portal away from the areas", far_portal, "portal_touch")
    expect("portal naming a missing area", unknown_area, "portal_areas")
    expect("open _col mesh", open_col, "col_manifold")
    expect("missing texture file", missing_texture, "texture")
    expect("unapplied rotation", rotated, "unapplied_rotation")
    expect("unapplied scale", scaled, "unapplied_scale")
    expect("duplicate area id", dup_area, "dup_area")
    expect("bent portal", bent_portal, "portal_planar")
    expect("flipped face", flipped, "normals", "warning")
    expect("n-gon", ngon, "ngon", "warning")
    expect("triangle budget", budget, "budget", "warning")
    expect("bad area id", bad_id, "area_id")
    expect("nested area collection", nested, "area_nested")

    check(naming.dedup_names(["a.001", "a", "a.002", "w_col.001", "w_col", "b.001"]) ==
          {"a.001": "a_2", "a.002": "a_3", "w_col.001": "w_2_col", "b.001": "b"}, "deterministic renames")
    check(naming.default_export_path("C:/r/game/sandbox/assets_src/levels/cave1.blend").replace("\\", "/")
          == "C:/r/game/sandbox/assets/levels/cave1.glb", "default export path from assets_src")

    # The extension, as Blender loads it.
    bpy.ops.wm.read_factory_settings(use_empty=True)
    dangine_blender.register()
    try:
        check(bpy.ops.dangine.new_cave() == {"FINISHED"}, "operator New cave")
        check(bpy.context.scene.unit_settings.system == "METRIC", "New cave sets metric units")
        check("DANgine rules" in bpy.data.texts, "New cave adds the rules text")
        check(bpy.ops.dangine.validate() == {"FINISHED"}, "operator Validate")
        check(dangine_blender._last["summary"].startswith("QC: 0 error(s)"), "panel list holds the QC summary")
        out = os.path.join(scratch, "operator_cave.glb")
        bpy.context.scene.dangine.export_path = out
        before = sorted(o.name for o in bpy.data.objects)
        bpy.data.objects["hall_rock"].hide_set(True)
        check(bpy.ops.dangine.export() == {"FINISHED"}, "operator Export to DANgine")
        check(os.path.isfile(out) and os.path.isfile(naming.report_path(out)), "export wrote .glb and .export.json")
        check(sorted(o.name for o in bpy.data.objects) == before, "export left the objects unchanged")
        check(bpy.data.objects["hall_rock"].hide_get(), "export kept the hidden object hidden")
        doc, _ = export.read_glb(out)
        check("hall_rock" in {n.get("name") for n in doc["nodes"]}, "objects hidden in the viewport are exported")
        bpy.data.objects["hall_rock"].scale.x = 2.0
        os.remove(out)
        try:
            res = bpy.ops.dangine.export()
        except RuntimeError:
            res = {"CANCELLED"}
        check(res == {"CANCELLED"} and not os.path.exists(out), "QC error blocks the operator export")
    finally:
        dangine_blender.unregister()

    if failures:
        print(f"test_qc_rules: {len(failures)} failure(s)")
        sys.exit(1)
    print("test_qc_rules: all checks passed")


main()
