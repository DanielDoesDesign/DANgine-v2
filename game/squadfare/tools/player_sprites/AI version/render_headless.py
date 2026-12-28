# Background (no GUI) version of rotation_render.py: the same armatures, action filter, 8 directions,
# camera shift for the torso and file layout, without the modal dialog. Never saves the .blend.
#   blender --background <file.blend> --python render_headless.py -- <out dir> [LEGS|TORSO|BOTH] [first|all] [action filter] [dir count]
import bpy
import math
import os
import sys
import time

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
out_dir = argv[0] if len(argv) > 0 else "//sprites_out"
which = argv[1] if len(argv) > 1 else "BOTH"
first_only = (argv[2] if len(argv) > 2 else "all") == "first"
only_action = argv[3] if len(argv) > 3 and argv[3] != "*" else None
dir_count = int(argv[4]) if len(argv) > 4 else 8

DIRECTIONS = ["1_s", "2_se", "3_e", "4_ne", "5_n", "6_nw", "7_w", "8_sw"]
TARGETS = {"LEGS": ("2.LegArmature", 0.0, 0.0), "TORSO": ("1.TorsoArmature", 0.0, 0.5)}
# The collections each pass shows (the file renders all of them; the other parts would stand still in the shot).
PASS_COLLECTIONS = {"LEGS": {"Legs"}, "TORSO": {"Body"}}


def show_only(names):
    for c in bpy.data.collections:
        c.hide_render = c.name not in names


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


scene = bpy.context.scene
base = bpy.path.abspath(out_dir)
os.makedirs(base, exist_ok=True)
cam = scene.camera
count = 0
started = time.time()
for key in (["LEGS", "TORSO"] if which == "BOTH" else [which]):
    name, shift_x, shift_y = TARGETS[key]
    obj = bpy.data.objects.get(name)
    if not obj:
        print(f"MISSING {name}")
        continue
    obj.animation_data_create()
    show_only(PASS_COLLECTIONS[key])
    actions = [a for a in bpy.data.actions if animates(a, obj) and (only_action is None or a.name == only_action)]
    print(f"== {name}: {[a.name for a in actions]}")
    rotation = obj.rotation_euler.copy()
    sx, sy = cam.data.shift_x, cam.data.shift_y
    cam.data.shift_x += shift_x
    cam.data.shift_y += shift_y
    # No action animates it (the torso: posed by hand): its current pose, as "Pose".
    for action in actions or [None]:
        if action is not None:
            obj.animation_data.action = action
            if hasattr(obj.animation_data, "action_slot") and obj.animation_data.action_slot is None and len(action.slots):
                obj.animation_data.action_slot = action.slots[0]
        label_name = action.name if action else "Pose"
        start, end = map(int, action.frame_range) if action else (scene.frame_current, scene.frame_current)
        frames = [start] if first_only else range(start, end + 1)
        for i, label in enumerate(DIRECTIONS[:dir_count]):
            obj.rotation_euler[2] = math.radians(45.0 * i)
            for frame in frames:
                scene.frame_set(frame)
                folder = os.path.join(base, name, label_name)
                os.makedirs(folder, exist_ok=True)
                path = os.path.join(folder, f"{label_name}_{label}_{frame - start:03d}.png")
                if os.path.exists(path):  # a run that stopped part way picks up where it was
                    continue
                scene.render.filepath = path
                bpy.ops.render.render(write_still=True)
                for image in bpy.data.images:  # as export_sprites.py: no render buffers piling up
                    if image.type == 'RENDER_RESULT':
                        image.buffers_free()
                count += 1
    obj.rotation_euler = rotation
    cam.data.shift_x, cam.data.shift_y = sx, sy
print(f"RENDERED {count} frames in {time.time() - started:.1f} s")
