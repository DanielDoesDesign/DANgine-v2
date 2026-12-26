"""Packs per-action, per-direction sprite strips into one atlas PNG plus the JSON that dangine_sprites8
reads (engine/modules/sprites8/include/dangine/sprites8/sheet.h). Python stdlib only.

    python tools/sprites/pack_sprites.py                 # the Male adventurer (free) and the Premium
                                                         # male / female sheets, from the reference project
    python tools/sprites/pack_sprites.py --source <Assets/sprites folder> --out <folder>

The sources are strips of equal cells, one PNG per action and direction, named <prefix>_<direction>.png
(walk_down.png, walk_left_up.png, Jump_Right_Down.png; any case, either side first). Each becomes a
row of the atlas; trailing empty cells are dropped. The feet (the JSON's pivot) are the lowest opaque
row of the first action's down-facing cells.

The sheets are third-party and dev only: the output goes to game/squadfare/assets_dev/ (git-ignored,
port/DECISIONS.md Q51). Tests use the committed placeholder (make_placeholder.py).
"""
import argparse
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from png import Image, read_png, write_png  # noqa: E402

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
REFERENCE = r"C:\softdev\reference\squadfare\Assets\sprites"

# Direction names as the engine spells them (sprites8 direction.h), in atlas order.
DIRECTIONS = ["down", "down_left", "down_right", "up", "up_left", "up_right", "left", "right"]
ALIASES = {"left_down": "down_left", "right_down": "down_right", "left_up": "up_left", "right_up": "up_right"}

# The Male adventurer (port/SOURCE_INDEX.md "Sprites"): 48 x 64 cells, 8 frames a strip; the free pack
# has idle, walk and death in six directions; run comes from the Premium pack when it is there.
# fps and looping as the source's SpriteFrames (male_spriteframe_no_gun.tres, SpriteManager.gd).
MALE_ADVENTURER = {
    "name": "male_adventurer",
    "cell": [48, 64],
    "pixelsPerMetre": 64,
    "actions": [
        {"name": "idle", "fps": 5, "loop": True, "dir": "The Male adventurer - Free/Idle", "prefix": "idle"},
        {"name": "walk", "fps": 10, "loop": True, "dir": "The Male adventurer - Free/Walk", "prefix": "walk"},
        {"name": "run", "fps": 10, "loop": True, "optional": True,
         "dir": "The Male adventurer - Premium/The Male adventurer - Premium/Run/Normal", "prefix": "run"},
        {"name": "death", "fps": 5, "loop": False, "dir": "The Male adventurer - Free/Death", "prefix": "death_normal"},
    ],
}


# The Premium packs (dev only): every action in three variants (Normal, Gun, Spear), one sheet per
# character and variant: male, male_gun, male_spear, female, female_gun, female_spear. Folder names and
# file prefixes differ between packs, so the prefix is found in each folder (premium_recipe).
PREMIUM_CHARACTERS = {
    "male": "The Male adventurer - Premium/The Male adventurer - Premium",
    "female": "The Female Adventurer - Premium/The Female Adventurer - Premium",
}
PREMIUM_VARIANTS = {"normal": "Normal", "gun": "Gun", "spear": "Spear"}
# action name, its folders (first found), fps, loops. Attack has no Normal variant.
PREMIUM_ACTIONS = [
    ("idle", ["Idle"], 5, True),
    ("walk", ["Walk"], 10, True),
    ("run", ["Run"], 10, True),
    ("dash", ["Dash"], 12, False),
    ("jump", ["Jump", "Jump - NEW"], 10, False),
    ("attack", ["Attack"], 12, False),
    ("death", ["Death"], 6, False),
]


def strip_prefix(folder):
    """The shortest file stem in `folder` that has <stem>_<direction>.png strips next to it."""
    if not os.path.isdir(folder):
        return None
    names = [n[:-4] for n in os.listdir(folder) if n.lower().endswith(".png")]
    best = None
    for stem in names:
        if any(o.lower().startswith(stem.lower() + "_") and direction_of(o[len(stem) + 1:]) for o in names):
            if best is None or len(stem) < len(best):
                best = stem
    return best


def premium_recipe(source_root, character, variant):
    actions = []
    for name, folders, fps, loop in PREMIUM_ACTIONS:
        for folder in folders:
            rel = f"{PREMIUM_CHARACTERS[character]}/{folder}/{PREMIUM_VARIANTS[variant]}"
            prefix = strip_prefix(os.path.join(source_root, rel))
            if prefix:
                actions.append({"name": name, "fps": fps, "loop": loop, "dir": rel, "prefix": prefix})
                break
    sheet = character if variant == "normal" else f"{character}_{variant}"
    return {"name": sheet, "cell": [48, 64], "pixelsPerMetre": 64, "actions": actions}


def direction_of(suffix):
    s = suffix.lower()
    s = ALIASES.get(s, s)
    return s if s in DIRECTIONS else None


def find_strips(folder, prefix):
    """{direction: path} for <prefix>_<direction>.png in `folder`."""
    found = {}
    if not os.path.isdir(folder):
        return found
    pattern = re.compile(re.escape(prefix) + r"_([A-Za-z_]+)\.png$", re.IGNORECASE)
    for name in sorted(os.listdir(folder)):
        m = pattern.match(name)
        if m:
            d = direction_of(m.group(1))
            if d:
                found[d] = os.path.join(folder, name)
    return found


def cell_empty(img, cx, cw, ch):
    for y in range(ch):
        row = (y * img.width + cx * cw) * 4
        if any(img.rgba[row + 4 * x + 3] for x in range(cw)):
            return False
    return True


def lowest_opaque_row(img, cw, ch, frames):
    lowest = -1
    for f in range(frames):
        for y in range(ch - 1, -1, -1):
            row = (y * img.width + f * cw) * 4
            if any(img.rgba[row + 4 * x + 3] for x in range(cw)):
                lowest = max(lowest, y)
                break
    return lowest


def pack(recipe, source_root, out_dir, quiet=False):
    """Packs `recipe` from `source_root`; writes <out_dir>/<name>.png and .json. Returns the JSON dict."""
    cw, ch = recipe["cell"]
    rows = []  # (action, direction, image, frames)
    for action in recipe["actions"]:
        strips = find_strips(os.path.join(source_root, action["dir"]), action["prefix"])
        if not strips:
            if action.get("optional"):
                if not quiet:
                    print(f"  {action['name']}: not found (optional), skipped")
                continue
            raise SystemExit(f"{action['name']}: no {action['prefix']}_<direction>.png in {action['dir']}")
        for d in DIRECTIONS:
            if d not in strips:
                continue
            img = read_png(strips[d])
            if img.height != ch or img.width % cw:
                raise SystemExit(f"{strips[d]}: {img.width}x{img.height} is not a strip of {cw}x{ch} cells")
            frames = img.width // cw
            while frames > 1 and cell_empty(img, frames - 1, cw, ch):
                frames -= 1
            rows.append((action, d, img, frames))
        if not quiet:
            print(f"  {action['name']}: {len([r for r in rows if r[0] is action])} directions")
    if not rows:
        raise SystemExit("nothing to pack")

    columns = max(r[3] for r in rows)
    atlas = Image(columns * cw, len(rows) * ch)
    doc = {"image": recipe["name"] + ".png", "cell": [cw, ch], "pivot": [cw // 2, ch],
           "pixelsPerMetre": recipe.get("pixelsPerMetre", 64), "actions": {}}
    for i, (action, d, img, frames) in enumerate(rows):
        atlas.paste(img.crop(0, 0, frames * cw, ch), 0, i * ch)
        entry = doc["actions"].setdefault(action["name"], {"fps": action["fps"], "loop": action["loop"], "clips": {}})
        entry["clips"][d] = {"row": i, "frames": frames}
    first = rows[0]
    feet = lowest_opaque_row(first[2], cw, ch, first[3])
    if feet >= 0:
        doc["pivot"][1] = feet + 1

    os.makedirs(out_dir, exist_ok=True)
    write_png(os.path.join(out_dir, recipe["name"] + ".png"), atlas)
    with open(os.path.join(out_dir, recipe["name"] + ".json"), "w", newline="\n") as f:
        json.dump(doc, f, indent=1)
        f.write("\n")
    if not quiet:
        print(f"wrote {recipe['name']}.png ({atlas.width}x{atlas.height}, {len(rows)} rows) and .json to {out_dir}")
    return doc


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--source", default=REFERENCE, help="the source project's Assets/sprites folder")
    ap.add_argument("--out", default=os.path.join(REPO, "game", "squadfare", "assets_dev", "sprites"),
                    help="where the atlas and JSON go")
    args = ap.parse_args()
    if not os.path.isdir(args.source):
        raise SystemExit(f"{args.source}: not found (the sheets are dev only; the game falls back to the placeholder)")
    print(f"packing {MALE_ADVENTURER['name']} from {args.source}")
    pack(MALE_ADVENTURER, args.source, args.out)
    for character in PREMIUM_CHARACTERS:
        if not os.path.isdir(os.path.join(args.source, PREMIUM_CHARACTERS[character])):
            print(f"{character}: the Premium pack is not there, skipped")
            continue
        for variant in PREMIUM_VARIANTS:
            recipe = premium_recipe(args.source, character, variant)
            print(f"packing {recipe['name']}")
            pack(recipe, args.source, args.out)


if __name__ == "__main__":
    main()
