"""Checks rendered frames (render_actions.py's output) and draws a preview to look at.

    python check_frames.py <render folder> [--scale 6] [--out <png>]

For every action, direction and frame in render.json it reports:
  missing   the frame was not written
  empty     nothing opaque in it
  edge      an opaque pixel on the frame's border (the sprite may be cut off: render with --pad)
  soft      half-transparent pixels (a bad EEVEE frame that render_actions.py could not fix)
and each action's box around all its frames, and where the feet's reference pixel is in it.

The preview (default <render folder>/preview.png): one block per action, left to right in render.json's
order (the report lists them); in a block a row per direction in the game's sheet order (left, up_left, up, up_right, right,
down_right, down, down_left) and a column per frame, magnified. A checkerboard shows transparency, the
red line is the feet's reference row and the blue tick its column; grey lines split the cells.
Exits 1 when any frame is missing, empty, on the edge or soft.
"""
import argparse
import os
import sys

from sheet_common import GAME_ROWS, Image, bbox, frame_path, load_meta, read_png, reference_pixel, union, \
    write_png

CHECKER = ((58, 58, 66, 255), (74, 74, 84, 255))
GRID = (120, 120, 120, 255)
FEET_ROW = (230, 60, 60, 255)
FEET_COL = (70, 140, 255, 255)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("folder")
    ap.add_argument("--scale", type=int, default=6)
    ap.add_argument("--out")
    args = ap.parse_args()
    meta = load_meta(args.folder, "render.json")
    w, h = meta["size"]
    ref = reference_pixel(meta["origin"])
    s = args.scale
    problems = []
    blocks = []
    print(f"{meta['blend']}: {w}x{h} frames, feet at {meta['origin']} (reference pixel {ref})")
    for action, info in meta["actions"].items():
        frames = info["frames"]
        dirs = info["dirs"]
        box = None
        cells = []
        for row, label in GAME_ROWS:
            line = []
            for f in frames:
                path = frame_path(args.folder, action, label, f)
                if label not in dirs:
                    line.append(None)
                    continue
                if not os.path.exists(path):
                    problems.append(f"missing {action} {label} {f}")
                    line.append(None)
                    continue
                img = read_png(path)
                b = bbox(img)
                if b is None:
                    problems.append(f"empty   {action} {label} {f}")
                elif b[0] == 0 or b[1] == 0 or b[2] == w or b[3] == h:
                    problems.append(f"edge    {action} {label} {f} box {b}")
                if any(0 < a < 255 for a in img.rgba[3::4]):
                    problems.append(f"soft    {action} {label} {f}")
                box = union(box, b)
                line.append(img)
            cells.append(line)
        if box:
            print(f"  {action}: {len(frames)} frames x {len(dirs)} dirs, box x {box[0]}..{box[2] - 1} "
                  f"y {box[1]}..{box[3] - 1} ({box[2] - box[0]}x{box[3] - box[1]}), "
                  f"margin left {box[0]} right {w - box[2]} top {box[1]} bottom {h - box[3]}")
        blocks.append(cells)

    cols = max(len(info["frames"]) for info in meta["actions"].values())
    cw, ch = w * s + 1, h * s + 1
    gap = 3 * s
    bw = cols * cw + 1 + gap  # actions side by side, left to right in render.json's order
    out = Image(len(blocks) * bw, len(GAME_ROWS) * ch + 1)
    for b, cells in enumerate(blocks):
        ox = b * bw
        for r, line in enumerate(cells):
            for c, img in enumerate(line):
                draw_cell(out, ox + c * cw + 1, r * ch + 1, img, w, h, s, ref)
        grid(out, ox, len(cells), len(cells[0]) if cells else 0, cw, ch)
    path = args.out or os.path.join(args.folder, "preview.png")
    write_png(path, out)
    print(f"preview: {path}")
    for p in problems:
        print("  " + p)
    print(f"CHECK {'FAIL' if problems else 'OK'}: {len(problems)} problems")
    sys.exit(1 if problems else 0)


def draw_cell(out, x0, y0, img, w, h, s, ref):
    for y in range(h):
        for x in range(w):
            p = img.pixel(x, y) if img else (0, 0, 0, 0)
            if p[3] == 0:
                p = CHECKER[((x // 4) + (y // 4)) % 2]
                if y == ref[1]:
                    p = FEET_ROW
                elif x == ref[0] and abs(y - ref[1]) <= 2:
                    p = FEET_COL
            elif p[3] < 255:
                p = (255, 0, 255, 255)  # a soft pixel shows magenta
            for dy in range(s):
                i = ((y0 + y * s + dy) * out.width + x0 + x * s) * 4
                out.rgba[i:i + s * 4] = bytes(p) * s


def grid(out, ox, rows, cols, cw, ch):
    for r in range(rows + 1):
        for x in range(cols * cw + 1):
            out.set_pixel(ox + x, r * ch, GRID)
    for c in range(cols + 1):
        for y in range(rows * ch + 1):
            out.set_pixel(ox + c * cw, y, GRID)


if __name__ == "__main__":
    main()
