"""Renders a vehicle's model to an 8-direction sprite sheet in the game's format (the stand-in the engine
shows while the vehicle is upright; tilted past the limit it is drawn live instead).

    blender -b --factory-startup --python render_vehicle_sheet.py -- <model.obj> <sheet path, no extension> <frames dir>

Writes <sheet>.png and <sheet>.json (as the characters' sheets: cell, pivot, pixelsPerMetre, actions ->
clips per direction -> row, frames; one action, "idle", one frame a direction) and keeps the frames in
<frames dir>/idle/<direction>_00.png. Each frame is checked before packing (mob_sprites' kit.frame_ok):
a bad GPU frame is rendered again, up to RETRIES times; one still bad stops the run and no sheet is packed.

- The model: the OBJ read as it is (metres, +Y up, the vehicle driving along -Z), with its texture
  sampled nearest and unlit (flat colours, as the game draws its models).
- The camera: the characters' sheets' (orthographic, 30 degrees down; the game's camera rig), at the
  game's sprite scale (PIXELS_PER_METRE); the cell fits the model in all 8 directions, the pivot is
  the model's origin (where its Transform stands).
- Directions: rows left, up_left, up, up_right, right, down_right, down, down_left, as the characters'
  sheets (down: facing the camera). The JSON's cameraPitch says the angle it was rendered at.
"""
import json
import math
import os
import sys

import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Euler, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "mob_sprites", "scripts"))
from kit import frame_ok  # noqa: E402

PIXELS_PER_METRE = 64.0
CAMERA_PITCH = -30.0          # degrees, the game's camera rig (camera_rig.cpp kPitch); the sheets' camera
CAMERA_ROT = (60.0, 0.0, 45.0)  # the characters' sheet camera (Blender degrees): 30 down, looking along (-1, 1)
MARGIN = 2                    # pixels round the model
RETRIES = 6
# the model's turn (x 45 degrees) that faces each direction; rows in this order (as render_sheet.py)
DIRS = [("left", 6), ("up_left", 5), ("up", 4), ("up_right", 3), ("right", 2),
        ("down_right", 1), ("down", 0), ("down_left", 7)]
REST_TURN = -135.0  # the model faces +Y (the game's -Z) as read; this turns it to face the camera (down)


def read_obj(path):
    """The OBJ's vertices (game space mapped to Blender's: x, -z, y), UVs, faces and its texture."""
    verts, uvs, faces, texture = [], [], [], None
    folder = os.path.dirname(path)
    for line in open(path, encoding="utf-8"):
        p = line.split()
        if not p:
            continue
        if p[0] == "v":
            x, y, z = map(float, p[1:4])
            verts.append((x, -z, y))
        elif p[0] == "vt":
            uvs.append((float(p[1]), float(p[2])))
        elif p[0] == "f":
            faces.append([(int(c.split("/")[0]) - 1, int(c.split("/")[1]) - 1 if "/" in c and c.split("/")[1] else -1) for c in p[1:]])
        elif p[0] == "mtllib":
            for m in open(os.path.join(folder, p[1]), encoding="utf-8"):
                q = m.split()
                if q and q[0] == "map_Kd":
                    texture = os.path.join(folder, q[1])
    return verts, uvs, faces, texture


def build_model(path):
    verts, uvs, faces, texture = read_obj(path)
    me = bpy.data.meshes.new("Vehicle")
    me.from_pydata(verts, [], [[i for i, _ in f] for f in faces])
    uv = me.uv_layers.new(name="UV")
    li = 0
    for f in faces:
        for _, t in f:
            uv.data[li].uv = uvs[t] if t >= 0 else (0.0, 0.0)
            li += 1
    mat = bpy.data.materials.new("Vehicle")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    if texture:
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = bpy.data.images.load(texture)
        tex.interpolation = "Closest"
        nt.links.new(tex.outputs["Color"], out.inputs["Surface"])  # unlit: the texel's colour as it is
    me.materials.append(mat)
    ob = bpy.data.objects.new("Model", me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def setup_scene(model):
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in {e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items} else "BLENDER_EEVEE"
    scene.render.film_transparent = True
    scene.render.filter_size = 0.0  # hard edges: every pixel clear or solid
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    if hasattr(scene, "eevee") and hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 1
    cd = bpy.data.cameras.new("SheetCam")
    cd.type = "ORTHO"
    cd.sensor_fit = "HORIZONTAL"
    cam = bpy.data.objects.new("SheetCam", cd)
    scene.collection.objects.link(cam)
    cam.rotation_euler = Euler([math.radians(a) for a in CAMERA_ROT])
    scene.camera = cam
    bpy.context.view_layer.update()
    rot = cam.matrix_world.to_quaternion()
    fwd, right, up = rot @ Vector((0, 0, -1)), rot @ Vector((1, 0, 0)), rot @ Vector((0, 1, 0))
    # The cell: the model's extent across and up the picture, in every direction, about its origin.
    lo, hi = Vector((0.0, 0.0)), Vector((0.0, 0.0))
    for _, turn in DIRS:
        model.rotation_euler = (0, 0, math.radians(REST_TURN + 45 * turn))
        bpy.context.view_layer.update()
        for v in model.data.vertices:
            w = model.matrix_world @ v.co
            p = Vector((w.dot(right), w.dot(up)))
            lo, hi = Vector((min(lo.x, p.x), min(lo.y, p.y))), Vector((max(hi.x, p.x), max(hi.y, p.y)))
    half_w = math.ceil(max(-lo.x, hi.x) * PIXELS_PER_METRE) + MARGIN
    top = math.ceil(hi.y * PIXELS_PER_METRE) + MARGIN
    bottom = math.ceil(-lo.y * PIXELS_PER_METRE) + MARGIN
    cell_w, cell_h = 2 * half_w, top + bottom
    cd.ortho_scale = cell_w / PIXELS_PER_METRE
    centre = up * ((top - bottom) * 0.5 / PIXELS_PER_METRE)  # the picture's middle, the origin `top` pixels down
    cam.location = centre - fwd * 30
    scene.render.resolution_x, scene.render.resolution_y = cell_w, cell_h
    scene.render.resolution_percentage = 100
    bpy.context.view_layer.update()
    p = world_to_camera_view(scene, cam, Vector((0, 0, 0)))
    return cell_w, cell_h, [int(round(p.x * cell_w)), int(round((1 - p.y) * cell_h))]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if len(argv) != 3:
        raise SystemExit(__doc__)
    obj, sheet, frames_dir = (os.path.abspath(a) for a in argv)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    model = build_model(obj)
    scene = bpy.context.scene
    cell_w, cell_h, pivot = setup_scene(model)
    out = os.path.join(frames_dir, "idle")
    os.makedirs(out, exist_ok=True)
    rendered = 0
    for dname, turn in DIRS:
        model.rotation_euler = (0, 0, math.radians(REST_TURN + 45 * turn))
        path = os.path.join(out, f"{dname}_00.png")
        tries = 0
        while not frame_ok(path):
            if tries == RETRIES:
                raise SystemExit(f"FRAME BAD>> {path} after {RETRIES} renders")
            tries += 1
            part = path[:-4] + ".part.png"  # renamed when whole: a crash never leaves a broken frame
            scene.render.filepath = part
            bpy.ops.render.render(write_still=True)
            os.replace(part, path)
            rendered += 1
    # pack: a row per direction, one frame each
    rows = len(DIRS)
    px = np.zeros((rows * cell_h, cell_w, 4), dtype=np.float32)
    clips = {}
    for row, (dname, _) in enumerate(DIRS):
        im = bpy.data.images.load(os.path.join(out, f"{dname}_00.png"))
        a = np.array(im.pixels[:], dtype=np.float32).reshape(cell_h, cell_w, 4)
        bpy.data.images.remove(im)
        y0 = (rows - 1 - row) * cell_h  # Blender's pixels run bottom-up
        px[y0:y0 + cell_h] = a
        clips[dname] = {"row": row, "frames": 1}
    img = bpy.data.images.new("sheet", cell_w, rows * cell_h, alpha=True)
    img.pixels = px.ravel()
    os.makedirs(os.path.dirname(sheet), exist_ok=True)
    img.filepath_raw = sheet + ".png"
    img.file_format = "PNG"
    img.save()
    meta = {"image": os.path.basename(sheet) + ".png", "cell": [cell_w, cell_h], "pivot": pivot,
            "pixelsPerMetre": PIXELS_PER_METRE, "cameraPitch": CAMERA_PITCH,
            "actions": {"idle": {"fps": 8.0, "loop": True, "clips": clips}}}
    with open(sheet + ".json", "w") as f:
        json.dump(meta, f, indent=1)
    print("SHEET>>", sheet + ".png", f"{cell_w}x{rows * cell_h}", "cell", cell_w, cell_h, "pivot", pivot, "rendered", rendered)


main()
