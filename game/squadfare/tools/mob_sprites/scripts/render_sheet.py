"""Renders a rigged mob to one sprite sheet in the game's format: every action, 8 directions, every frame.

    blender -b mobs/<Name>.blend --python scripts/render_sheet.py -- <sheet path, no extension> <frames dir>

Writes <sheet>.png and <sheet>.json (as assets/sprites/player/legs.json: cell, pivot, pixelsPerMetre,
actions -> fps, loop, clips per direction -> row, frames). The frames go to <frames dir> first, kept there
(<action>/<direction>_<nn>.png); a frame that is already there and good is not rendered again, so a stopped
run resumes.

- Every frame is checked (frame_ok), the ones already there too: the GPU (OpenGL on D3D12) now and then
  renders an empty, black or smeared frame without failing. A bad frame is rendered again, up to RETRIES
  times; one that stays bad stops the run.

- The camera: the game's view angle (the template camera's), orthographic, the player sheets' pixel scale
  (PX_PER_UNIT), a CELL_W x CELL_H cell round the body (BELOW of it under the
  framing, so a body lying toward the camera, a death, stays in it); the pivot is the world origin's pixel (the feet).
- The actions: every action that keys a bone. Names as the player's sheet (Walk_Diagonal_Forward ->
  walk_diag_forward), a "<Name>_" prefix dropped (Grunt_Attack -> attack). A looping action drops its last
  frame (it repeats the first); attack and death are one-shots and keep every frame.
- Bones an action does not key hold the file's saved pose (the grunt's arms up while the legs run).
- Directions: the model turns 45 degrees a step; rows go left, up_left, up, up_right, right, down_right,
  down, down_left per action, as the player's sheet.
"""
import json
import math
import os
import re
import sys

import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

CELL_W = 64
BELOW = 16                   # extra pixels under the feet: room for a body lying toward the camera
CELL_H = CELL_W + BELOW
PX_PER_UNIT = 11.43          # pixels per Blender unit, as the player's sheets
PIXELS_PER_METRE = 64.0      # the player sheets' game scale at that size
CENTRE = Vector((0, 0, 2.85))  # what the camera aims at (the body's middle)
FPS = 10.0
ONE_SHOTS = ("attack", "death", "hit")
RETRIES = 6
# the model's turn (x 45 degrees) that faces each direction; rows in this order
DIRS = [("left", 6), ("up_left", 5), ("up", 4), ("up_right", 3), ("right", 2),
        ("down_right", 1), ("down", 0), ("down_left", 7)]


def bone_actions():
    def keys_bones(ac):
        try:
            fcs = list(ac.fcurves)
        except AttributeError:
            fcs = [fc for layer in ac.layers for strip in layer.strips
                   for cb in strip.channelbags for fc in cb.fcurves]
        return any(fc.data_path.startswith("pose.bones") for fc in fcs)
    return sorted((a for a in bpy.data.actions if keys_bones(a)), key=lambda a: a.name)


def sheet_name(action, mob):
    n = action.name
    if n.lower().startswith(mob.lower() + "_"):
        n = n[len(mob) + 1:]
    n = n.lower().replace("diagonal", "diag")
    return re.sub(r"[^a-z0-9_]", "_", n)


def frame_ok(path):
    """A good frame: a transparent background round some body, every pixel either clear or solid (the
    palette is flat, unfiltered). Bad: missing, empty, mostly solid (a black or smeared frame), or soft."""
    if not os.path.exists(path):
        return False
    try:
        im = bpy.data.images.load(path)
        a = np.array(im.pixels[:], dtype=np.float32)[3::4]
        bpy.data.images.remove(im)
    except RuntimeError:
        return False
    solid = int((a > 0.5).sum())
    soft = int(((a > 0.02) & (a < 0.98)).sum())
    return 0 < solid < a.size // 2 and soft < a.size // 20


def setup_camera(scene):
    rot = scene.camera.matrix_world.to_quaternion()   # the template camera's angle, kept
    fwd = rot @ Vector((0, 0, -1))
    cd = bpy.data.cameras.new("SheetCam")
    cd.type = 'ORTHO'
    cd.ortho_scale = CELL_W / PX_PER_UNIT
    cd.sensor_fit = 'HORIZONTAL'  # the width sets the scale; the height is CELL_H at the same scale
    cam = bpy.data.objects.new("SheetCam", cd)
    scene.collection.objects.link(cam)
    cam.matrix_world = rot.to_matrix().to_4x4()
    up = rot @ Vector((0, 1, 0))
    cam.location = CENTRE - fwd * 30 - up * (BELOW / 2 / PX_PER_UNIT)  # the extra rows under the feet
    scene.camera = cam
    scene.render.resolution_x, scene.render.resolution_y = CELL_W, CELL_H
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    bpy.context.view_layer.update()
    p = world_to_camera_view(scene, cam, Vector((0, 0, 0)))
    return [int(round(p.x * CELL_W)), int(round((1 - p.y) * CELL_H))]


def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    if len(argv) != 2:
        raise SystemExit(__doc__)
    sheet, frames_dir = os.path.abspath(argv[0]), os.path.abspath(argv[1])
    mob = os.path.splitext(os.path.basename(bpy.data.filepath))[0]
    scene = bpy.context.scene
    rig = bpy.data.objects["MobRig"]
    model = bpy.data.objects["Model"]
    for o in scene.objects:
        if o.name.startswith("Weapon"):
            o.hide_render = True
    pivot = setup_camera(scene)

    # the saved pose, held by the bones an action leaves alone
    base = {pb.name: (pb.location.copy(), pb.rotation_quaternion.copy(), pb.rotation_euler.copy(),
                      pb.scale.copy()) for pb in rig.pose.bones}

    plan = []  # (sheet action name, blender action, frames, loop)
    for ac in bone_actions():
        name = sheet_name(ac, mob)
        f0, f1 = int(ac.frame_range[0]), int(ac.frame_range[1])
        loop = not any(s in name for s in ONE_SHOTS)
        frames = list(range(f0, f1)) if loop else list(range(f0, f1 + 1))
        plan.append((name, ac, frames, loop))

    for name, ac, frames, loop in plan:
        for pb in rig.pose.bones:
            loc, q, e, s = base[pb.name]
            pb.location, pb.rotation_quaternion, pb.rotation_euler, pb.scale = loc, q, e, s
        rig.animation_data.action = ac
        if ac.slots:
            rig.animation_data.action_slot = ac.slots[0]
        out = os.path.join(frames_dir, name)
        os.makedirs(out, exist_ok=True)
        done = 0
        for dname, turn in DIRS:
            model.rotation_euler = (0, 0, math.radians(45 * turn))
            for i, f in enumerate(frames):
                path = os.path.join(out, f"{dname}_{i:02d}.png")
                tries = 0
                while not frame_ok(path):
                    if tries == RETRIES:
                        raise SystemExit(f"FRAME BAD>> {path} after {RETRIES} renders")
                    tries += 1
                    scene.frame_set(f)
                    part = path[:-4] + ".part.png"  # renamed when whole: a crash never leaves a broken frame
                    scene.render.filepath = part
                    bpy.ops.render.render(write_still=True)
                    os.replace(part, path)
                    done += 1
                if tries > 1:
                    print(f"RETRY>> {name} {dname} {i}: good after {tries} renders")
        print(f"ACTION>> {name}: {len(frames)} frames x 8, {done} rendered")

    # pack: a row per action and direction, a column per frame
    cols = max(len(fr) for _, _, fr, _ in plan)
    rows = len(plan) * len(DIRS)
    px = np.zeros((rows * CELL_H, cols * CELL_W, 4), dtype=np.float32)
    meta = {"image": os.path.basename(sheet) + ".png", "cell": [CELL_W, CELL_H], "pivot": pivot,
            "pixelsPerMetre": PIXELS_PER_METRE,
            "actions": {}}
    row = 0
    for name, _, frames, loop in plan:
        clips = {}
        for dname, turn in DIRS:
            for i in range(len(frames)):
                im = bpy.data.images.load(os.path.join(frames_dir, name, f"{dname}_{i:02d}.png"))
                a = np.array(im.pixels[:], dtype=np.float32).reshape(CELL_H, CELL_W, 4)
                bpy.data.images.remove(im)
                y0 = (rows - 1 - row) * CELL_H          # Blender's pixels run bottom-up
                px[y0:y0 + CELL_H, i * CELL_W:(i + 1) * CELL_W] = a
            clips[dname] = {"row": row, "frames": len(frames)}
            row += 1
        meta["actions"][name] = {"fps": FPS, "loop": loop, "clips": clips}
    os.makedirs(os.path.dirname(sheet), exist_ok=True)
    img = bpy.data.images.new("sheet", cols * CELL_W, rows * CELL_H, alpha=True)
    img.pixels[:] = px.ravel()
    img.filepath_raw = sheet + ".png"
    img.file_format = 'PNG'
    img.save()
    with open(sheet + ".json", "w") as f:
        json.dump(meta, f, indent=1)
    print("SHEET>>", sheet + ".png", f"{cols * CELL_W}x{rows * CELL_H}", len(plan), "actions", "pivot", pivot)


main()
