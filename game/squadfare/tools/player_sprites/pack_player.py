"""Packs the player's two-layer sheets (rendered from the source's Blender rig, Assets/PlayerRig/) into
the sheets dangine_sprites8 reads (sheet.h). Python stdlib only. The art is the user's own: the output
is committed, in game/squadfare/assets/sprites/player/.

    python tools/sprites/pack_player.py
    python tools/sprites/pack_player.py --source <Assets/sprites/player folder> --out <folder>

The sources (Assets/sprites/player/): 32 px cells, a row per direction in the order of
PartSpriteManager.gd's DIR_NAMES (left, up_left, up, up_right, right, down_right, down, down_left).
  Idle-Sheet.png, Walk_Forward-Sheet.png  the legs, 8 frames a row: one atlas, idle rows then walk rows
  TorsoAim-Sheet.png                       the torso, 7 columns of arm pitch (3 flat): one action, "aim"
"""
import argparse
import json
import os
import sys

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(REPO, "tools", "sprites"))  # the engine's stdlib PNG reader
from png import Image, read_png, write_png  # noqa: E402

REFERENCE = r"C:\softdev\reference\squadfare\Assets\sprites\player"
DIRS = ["left", "up_left", "up", "up_right", "right", "down_right", "down", "down_left"]
CELL = 32
FPS = 10.0  # PartSpriteManager.legs_anim_fps


def feet(img, row):
    """The row below the lowest opaque pixel of one direction's cells (the pivot's y)."""
    for y in range(CELL - 1, -1, -1):
        for x in range(img.width):
            if img.pixel(x, row * CELL + y)[3] > 0:
                return y + 1
    return CELL


def clips(first_row, frames):
    return {d: {"row": first_row + i, "frames": frames} for i, d in enumerate(DIRS)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--source", default=REFERENCE)
    ap.add_argument("--out", default=os.path.join(REPO, "game", "squadfare", "assets", "sprites", "player"))
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)

    idle = read_png(os.path.join(args.source, "Idle-Sheet.png"))
    walk = read_png(os.path.join(args.source, "Walk_Forward-Sheet.png"))
    torso = read_png(os.path.join(args.source, "TorsoAim-Sheet.png"))
    pivot = [CELL // 2, feet(idle, DIRS.index("down"))]

    legs = Image(max(idle.width, walk.width), idle.height + walk.height)
    legs.paste(idle, 0, 0)
    legs.paste(walk, 0, idle.height)
    write_png(os.path.join(args.out, "legs.png"), legs)
    with open(os.path.join(args.out, "legs.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"image": "legs.png", "cell": [CELL, CELL], "pivot": pivot, "pixelsPerMetre": 64,
                   "actions": {"idle": {"fps": FPS, "loop": True, "clips": clips(0, idle.width // CELL)},
                               "walk": {"fps": FPS, "loop": True, "clips": clips(8, walk.width // CELL)}}},
                  f, indent=1)
    write_png(os.path.join(args.out, "torso.png"), torso)
    with open(os.path.join(args.out, "torso.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump({"image": "torso.png", "cell": [CELL, CELL], "pivot": pivot, "pixelsPerMetre": 64,
                   "actions": {"aim": {"fps": 0, "loop": True, "clips": clips(0, torso.width // CELL)}}},
                  f, indent=1)
    print(f"legs.png {legs.width}x{legs.height}, torso.png {torso.width}x{torso.height}, feet at {pivot} -> {args.out}")


if __name__ == "__main__":
    main()
