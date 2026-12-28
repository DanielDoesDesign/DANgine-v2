"""Cuts every action + direction sequence down to the smallest box that holds all its frames, keeping
the feet's reference pixel so the packer can line them up again.

    python trim_sequences.py <render folder> <trimmed folder>

Reads render_actions.py's frames and render.json. Writes the cropped frames under the same names and
trim.json: per action and direction, "box" [x, y, w, h] (where the crop sat in the rendered frame) and
"pivot" [x, y] (the reference pixel, the feet, inside the crop). One box per sequence, not per frame,
so a sequence's frames still line up with each other when played straight from the crops.
"""
import argparse
import os

from sheet_common import GAME_ROWS, bbox, frame_path, load_meta, read_png, reference_pixel, save_meta, union, \
    write_png


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("source")
    ap.add_argument("out")
    args = ap.parse_args()
    meta = load_meta(args.source, "render.json")
    ref = reference_pixel(meta["origin"])
    out = {"source": meta["blend"], "size": meta["size"], "reference": ref, "actions": {}}
    saved = 0
    for action, info in meta["actions"].items():
        os.makedirs(os.path.join(args.out, action), exist_ok=True)
        seqs = {}
        for _, label in GAME_ROWS:
            if label not in info["dirs"]:
                continue
            imgs = {f: read_png(frame_path(args.source, action, label, f)) for f in info["frames"]}
            box = None
            for img in imgs.values():
                box = union(box, bbox(img))
            if box is None:
                print(f"EMPTY {action} {label}: every frame is clear, skipped")
                continue
            x, y, w, h = box[0], box[1], box[2] - box[0], box[3] - box[1]
            for f, img in imgs.items():
                write_png(frame_path(args.out, action, label, f), img.crop(x, y, w, h))
                saved += 1
            seqs[label] = {"box": [x, y, w, h], "pivot": [ref[0] - x, ref[1] - y]}
            print(f"  {action} {label}: {w}x{h} at ({x},{y}), feet at {seqs[label]['pivot']}")
        out["actions"][action] = {"frames": info["frames"], "dirs": seqs}
    save_meta(args.out, "trim.json", out)
    print(f"TRIMMED {saved} frames -> {args.out}")


if __name__ == "__main__":
    main()
