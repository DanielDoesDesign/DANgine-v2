"""What the sprite-sheet tools share (check_frames.py, trim_sequences.py, pack_sheet.py). Python stdlib
only; PNGs go through the engine's reader (tools/sprites/png.py).

The rig's eight directions (render_actions.py, export_sprites.py: the armature turned 45 degrees a step)
and the rows of the game's sheets (PartSpriteManager.gd's DIR_NAMES, sheet.h) pair up as GAME_ROWS:
proven against the source's own Idle and Walk_Forward sheets, which the rig reproduces pixel for pixel.
"""
import json
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "sprites"))
from png import Image, read_png, write_png  # noqa: E402,F401

# (game row name, the rig's direction label), in the sheet's row order.
GAME_ROWS = [("left", "7_w"), ("up_left", "6_nw"), ("up", "5_n"), ("up_right", "4_ne"),
             ("right", "3_e"), ("down_right", "2_se"), ("down", "1_s"), ("down_left", "8_sw")]


def load_meta(folder, name):
    with open(os.path.join(folder, name), encoding="utf-8") as f:
        return json.load(f)


def save_meta(folder, name, meta):
    with open(os.path.join(folder, name), "w", encoding="utf-8", newline="\n") as f:
        json.dump(meta, f, indent=1)


def frame_name(action, label, frame):
    return f"{action}_{label}_{frame:03d}.png"


def frame_path(folder, action, label, frame):
    return os.path.join(folder, action, frame_name(action, label, frame))


def bbox(img):
    """(x0, y0, x1, y1) of the opaque pixels, x1/y1 one past the last; None when the frame is empty."""
    x0, y0, x1, y1 = img.width, img.height, 0, 0
    for y in range(img.height):
        row = img.rgba[y * img.width * 4:(y + 1) * img.width * 4]
        for x in range(img.width):
            if row[x * 4 + 3]:
                x0, y0, x1, y1 = min(x0, x), min(y0, y), max(x1, x + 1), max(y1, y + 1)
    return (x0, y0, x1, y1) if x1 else None


def union(a, b):
    if a is None:
        return b
    if b is None:
        return a
    return (min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3]))


def reference_pixel(origin):
    """The whole pixel the world origin (the feet) falls in: every frame lines up on it."""
    return [int(origin[0]), int(origin[1])]
