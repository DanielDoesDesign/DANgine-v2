# Renders a rig's actions to frames, the way export_sprites.py does, from the command line (no GUI).
# Never saves the .blend.
#
#   blender --background <file.blend> --python render_actions.py -- <out dir> [options]
#     --actions Idle,Walk_Forward   only these actions (default: every action that moves the armature)
#     --frames all|trial|0,3,7      all: the action's frames, its last one dropped (it closes the loop:
#                                   export_sprites.py's 0..7 for a 0..8 walk); trial: first, middle, last
#     --dirs 1_s,3_e                only these directions (default: all eight)
#     --pad N                       N extra pixels each side at the same pixel scale (the ortho scale
#                                   grows with the frame), for a trim afterwards
#     --armature NAME               default: the first armature, as export_sprites.py
#     --resume                      skip frames already written clean (a run that stopped part way)
#
# One Blender session crashes after a few hundred renders on this machine (OpenGLOn12.dll, the GL on
# D3D12 layer): render_all.py runs a session per action and starts it again when it falls over.
#
# Output, the same names as export_sprites.py: <out>/<Action>/<Action>_<dir>_<frame:03>.png, and
# <out>/render.json: the frame size and the pixel the world origin (the feet, on the ground) lands on,
# measured from the top left. trim_sequences.py and pack_sheet.py line every frame up on that pixel.
import bpy
import json
import math
import os
import sys
import time

from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

DIRECTIONS = ["1_s", "2_se", "3_e", "4_ne", "5_n", "6_nw", "7_w", "8_sw"]
# Blender 5.3's EEVEE in the background now and then writes a bad frame: the background filled in
# (alpha 251) or the whole frame nearly clear (alpha 8). The rig renders with no anti-aliasing (filter
# 0), so a good frame's alpha is only 0 or 255; anything between is rendered again.
RETRIES = 3


def clean(path):
    image = bpy.data.images.load(path, check_existing=False)
    try:
        pixels = [0.0] * (image.size[0] * image.size[1] * 4)
        image.pixels.foreach_get(pixels)
        return all(a == 0.0 or a == 1.0 for a in pixels[3::4])
    finally:
        bpy.data.images.remove(image)


def options():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    opts = {"out": argv[0] if argv else "//frames", "actions": None, "frames": "all", "dirs": None, "pad": 0,
            "armature": None, "resume": False}
    i = 1
    while i < len(argv):
        key = argv[i].lstrip("-")
        if key == "resume":
            opts[key] = True
            i += 1
            continue
        opts[key] = argv[i + 1]
        i += 2
    opts["pad"] = int(opts["pad"])
    return opts


def action_paths(action):
    """Every f-curve data path of an action: the legacy list, else the slotted layers (Blender 4.4+)."""
    paths = []
    legacy = getattr(action, "fcurves", None)
    if legacy is not None:
        try:
            paths += [fc.data_path for fc in legacy]
        except Exception:
            pass
    for layer in getattr(action, "layers", []):
        for strip in layer.strips:
            for bag in getattr(strip, "channelbags", []):
                paths += [fc.data_path for fc in bag.fcurves]
    return paths


def animates(action, obj):
    for path in action_paths(action):
        if path.startswith("pose.bones"):
            try:
                if path.split('"')[1] in obj.pose.bones:
                    return True
            except IndexError:
                continue
    return False


def frames_of(action, mode):
    start, end = map(int, action.frame_range)
    frames = list(range(start, max(end, start + 1)))
    if mode == "all":
        return frames, start
    if mode == "trial":
        return sorted({frames[0], frames[len(frames) // 2], frames[-1]}), start
    return [start + int(f) for f in mode.split(",")], start


def main():
    opts = options()
    scene = bpy.context.scene
    cam = scene.camera
    render = scene.render
    arm = bpy.data.objects.get(opts["armature"]) if opts["armature"] else \
        next((o for o in bpy.data.objects if o.type == 'ARMATURE'), None)
    if arm is None:
        print("RENDER_ERROR no armature")
        return
    pivot = bpy.data.objects.get("ExportPivot") or arm
    arm.animation_data_create()

    base = bpy.path.abspath(opts["out"])
    os.makedirs(base, exist_ok=True)
    pad = opts["pad"]
    if pad:  # the same metres a pixel, a bigger frame
        size = render.resolution_x
        cam.data.ortho_scale *= (size + 2 * pad) / size
        render.resolution_x += 2 * pad
        render.resolution_y += 2 * pad
    width = render.resolution_x * render.resolution_percentage // 100
    height = render.resolution_y * render.resolution_percentage // 100

    scene.frame_set(scene.frame_current)
    origin = world_to_camera_view(scene, cam, Vector((0.0, 0.0, 0.0)))
    meta = {"blend": os.path.basename(bpy.data.filepath), "armature": arm.name, "size": [width, height],
            "origin": [round(origin.x * width, 3), round((1.0 - origin.y) * height, 3)],
            "orthoScale": cam.data.ortho_scale, "pad": pad, "actions": {}}

    wanted = set(opts["actions"].split(",")) if opts["actions"] else None
    actions = [a for a in bpy.data.actions if animates(a, arm) and (wanted is None or a.name in wanted)]
    dirs = opts["dirs"].split(",") if opts["dirs"] else DIRECTIONS
    rotation = pivot.rotation_euler.copy()
    count, started, bad = 0, time.time(), []
    for action in actions:
        arm.animation_data.action = action
        if hasattr(arm.animation_data, "action_slot") and arm.animation_data.action_slot is None \
                and len(action.slots):
            arm.animation_data.action_slot = action.slots[0]
        frames, start = frames_of(action, opts["frames"])
        meta["actions"][action.name] = {"frames": [f - start for f in frames], "dirs": dirs}
        folder = os.path.join(base, action.name)
        os.makedirs(folder, exist_ok=True)
        for label in dirs:
            pivot.rotation_euler[2] = rotation[2] + math.radians(45.0 * DIRECTIONS.index(label))
            for frame in frames:
                scene.frame_set(frame)
                path = os.path.join(folder, f"{action.name}_{label}_{frame - start:03d}.png")
                render.filepath = path
                if opts["resume"] and os.path.exists(path) and clean(path):
                    continue
                for attempt in range(RETRIES):
                    bpy.ops.render.render(write_still=True)
                    for image in bpy.data.images:  # as export_sprites.py: no render buffers piling up
                        if image.type == 'RENDER_RESULT':
                            image.buffers_free()
                    if clean(path):
                        break
                    print(f"RETRY {os.path.basename(path)}: half-transparent pixels (a bad EEVEE frame)")
                else:
                    bad.append(os.path.basename(path))
                count += 1
    pivot.rotation_euler = rotation
    path = os.path.join(base, "render.json")
    if os.path.exists(path):  # runs of single actions add up (render_all.py)
        with open(path, encoding="utf-8") as f:
            old = json.load(f)
        if old.get("size") == meta["size"] and old.get("origin") == meta["origin"]:
            meta["actions"] = {**old.get("actions", {}), **meta["actions"]}
    meta["bad"] = bad  # this run's; check_frames.py finds any bad frame on disk
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, indent=1)
    print(f"RENDERED {count} frames of {[a.name for a in actions]} in {time.time() - started:.1f} s -> {base}")
    if bad:
        print(f"RENDER_BAD {len(bad)} frames still bad after {RETRIES} tries: {bad}")


main()
