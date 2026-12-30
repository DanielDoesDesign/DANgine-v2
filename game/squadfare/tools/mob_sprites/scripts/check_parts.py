"""Checks every piece in the parts library against the rule in kit.py.

    blender -b Parts.blend --python scripts/check_parts.py

Per piece: named <Slot>.<Name> and in its slot's collection; faces wound outward; every face's UVs in one
palette cell; the palette material. Prints one line per problem and a summary; exits 1 on problems.
"""
import os
import sys
import bpy
import bmesh

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit


def report():
    problems = []
    count = 0
    for slot in kit.SLOTS:
        coll = bpy.data.collections.get(slot)
        if coll is None:
            problems.append(f"no collection {slot}")
            continue
        for ob in coll.objects:
            count += 1
            if ob.type != 'MESH':
                problems.append(f"{ob.name}: not a mesh")
                continue
            if not ob.name.startswith(slot + ".") or ob.name.count(".") != 1:
                problems.append(f"{ob.name}: name is not {slot}.<Name>")
            bm = bmesh.new()
            bm.from_mesh(ob.data)
            bm.normal_update()
            bad = kit.inward_faces(bm)
            bm.free()
            if bad:
                problems.append(f"{ob.name}: {bad} faces wound inward")
            bad = kit.off_palette_faces(ob.data)
            if bad:
                problems.append(f"{ob.name}: {bad} faces not in one palette cell")
            mats = [m.name if m else None for m in ob.data.materials]
            if mats != ["Palette"]:
                problems.append(f"{ob.name}: materials {mats}, not ['Palette']")
    for p in problems:
        print("PROBLEM>>", p)
    print(f"CHECK>> {count} pieces, {len(problems)} problems")
    return problems


if __name__ == "__main__":
    sys.exit(1 if report() else 0)
