"""Packs trimmed sequences (trim_sequences.py) into one sheet the game reads (dangine_sprites8, sheet.h):
an atlas of equal cells, 8 rows per action in the game's direction order, and its JSON.

    python pack_sheet.py <trimmed folder> <out folder> --name legs [--tight] [--pivot feet|origin]
                         [--map Idle=idle,Walk_Forward=walk_forward] [--fps 10] [--ppm 64]
                         [--reverse walk_strafe,walk_diag_forward]

Every frame is placed so its feet reference pixel lands on the same cell pixel.
  cell     default: the rendered frame's size with the reference where the render had it, grown only
           when a sequence reaches past it (then the old layout is kept and the game sees no change).
           --tight: the smallest cell that holds every sequence around the reference.
  pivot    the JSON's feet. feet (default, the rule the sheets in the game were packed with): the
           reference column, and the row under the lowest opaque pixel of the idle's "down" clip (the
           first action's when there is no idle; never a fly, whose feet hang). origin: the reference pixel itself (where the world origin projects).
  reverse  game actions to add again played backwards, as "<name>_reverse" (8 more rows each): a walk
           to one side run backwards is the walk to the other (the user: flip/reverse the animations).
  map      the rig's action names to the game's (default: DEFAULT_MAP); actions not in it keep their
           own name in snake case. The order of the actions in the sheet is trim.json's.
"""
import argparse
import os
import re

from sheet_common import GAME_ROWS, Image, frame_path, load_meta, read_png, save_meta, write_png

DEFAULT_MAP = {
    "Idle": "idle",
    "Walk_Forward": "walk_forward",
    "Walk_Backward": "walk_backward",
    "Walk_Strafe": "walk_strafe",
    "Walk_Diagonal_Forward": "walk_diag_forward",
    "Walk_Diagonal_Backward": "walk_diag_backward",
    "Walk_Diagonal_Back_Left": "walk_diag_backward",
    "Fly_Forward": "fly_forward",
    "Fly_Backward": "fly_backward",
}


def snake(name):
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source")
    ap.add_argument("out")
    ap.add_argument("--name", required=True)
    ap.add_argument("--tight", action="store_true")
    ap.add_argument("--pivot", choices=["feet", "origin"], default="feet")
    ap.add_argument("--map")
    ap.add_argument("--fps", type=float, default=10.0)  # PartSpriteManager.legs_anim_fps
    ap.add_argument("--ppm", type=float, default=64.0)
    ap.add_argument("--reverse", default="")
    args = ap.parse_args()
    meta = load_meta(args.source, "trim.json")
    names = dict(DEFAULT_MAP)
    if args.map:
        names.update(dict(pair.split("=") for pair in args.map.split(",")))

    # Room needed around the reference: left, up, right, down (the reference pixel counts as right/down).
    rw, rh = meta["size"]
    ref = meta["reference"]
    need = [0, 0, 0, 0] if args.tight else [ref[0], ref[1], rw - ref[0], rh - ref[1]]
    for info in meta["actions"].values():
        for seq in info["dirs"].values():
            (px, py), (_, _, w, h) = seq["pivot"], seq["box"]
            need = [max(need[0], px), max(need[1], py), max(need[2], w - px), max(need[3], h - py)]
    cell = [need[0] + need[2], need[1] + need[3]]
    at = [need[0], need[1]]  # the reference pixel in the cell

    reverse = [r for r in args.reverse.split(",") if r]
    actions = [(a, info, names.get(a, snake(a)), False) for a, info in meta["actions"].items()]
    for r in reverse:
        found = [(a, info) for a, info, game, _ in actions if game == r]
        if not found:
            raise SystemExit(f"--reverse {r}: no such action")
        actions.append((found[0][0], found[0][1], r + "_reverse", True))
    cols = max(len(info["frames"]) for _, info, _, _ in actions)
    sheet = Image(cols * cell[0], len(actions) * len(GAME_ROWS) * cell[1])
    doc_actions = {}
    feet_row = None
    for a, (action, info, game, backwards) in enumerate(actions):
        if game in doc_actions:
            raise SystemExit(f"two actions map to '{game}': rename one with --map")
        clips = {}
        for r, (row_name, label) in enumerate(GAME_ROWS):
            seq = info["dirs"].get(label)
            if seq is None:
                continue
            row = a * len(GAME_ROWS) + r
            ox, oy = at[0] - seq["pivot"][0], at[1] - seq["pivot"][1]
            order = info["frames"][::-1] if backwards else info["frames"]
            for c, f in enumerate(order):
                sheet.paste(read_png(frame_path(args.source, action, label, f)),
                            c * cell[0] + ox, row * cell[1] + oy)
            clips[row_name] = {"row": row, "frames": len(info["frames"])}
            if row_name == "down" and (game == "idle" or feet_row is None):
                feet_row = oy + seq["box"][3]
        doc_actions[game] = {"fps": args.fps, "loop": True, "clips": clips}

    for i in range(0, len(sheet.rgba), 4):  # nothing kept under clear pixels
        if sheet.rgba[i + 3] == 0:
            sheet.rgba[i:i + 3] = bytes(3)
    pivot = [at[0], feet_row] if args.pivot == "feet" and feet_row is not None else at
    os.makedirs(args.out, exist_ok=True)
    image = f"{args.name}.png"
    write_png(os.path.join(args.out, image), sheet)
    save_meta(args.out, f"{args.name}.json", {"image": image, "cell": cell, "pivot": pivot,
                                              "pixelsPerMetre": args.ppm, "actions": doc_actions})
    print(f"PACKED {image} {sheet.width}x{sheet.height}: cell {cell}, pivot {pivot}, "
          f"actions {list(doc_actions)} -> {args.out}")


if __name__ == "__main__":
    main()
