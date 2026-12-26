"""Makes the committed placeholder character sheet (game/squadfare/assets/sprites/test/placeholder.png
and .json): the Male adventurer's layout (48 x 64 cells, 8 frames; idle, walk and death in six
directions, run in eight) drawn as a plain figure, so tests and checkouts without the dev-only sheets
still have a character. Python stdlib only.

    python tools/sprites/make_placeholder.py

It draws one strip per action and direction, named like the source sheets, into a temporary folder
and packs them with pack_sprites.pack, so the packer is exercised too.

The figure: a body coloured by action (idle blue, walk green, run orange, death red), feet at row 44;
the face (two light eyes) shows on the sides facing the camera, a dark back on the others, and a
nose pixel points the way it faces on screen. Frame f lights f + 1 pixels of the tick bar at the top.
"""
import math
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pack_sprites import DIRECTIONS, REPO, pack  # noqa: E402
from png import Image, write_png  # noqa: E402

CW, CH, FRAMES, FEET = 48, 64, 8, 44
SIX = ["down", "down_left", "down_right", "up", "up_left", "up_right"]
ACTIONS = [  # name, fps, loop, colour, directions
    ("idle", 5, True, (70, 110, 200), SIX),
    ("walk", 10, True, (70, 170, 90), SIX),
    ("run", 10, True, (220, 140, 50), DIRECTIONS),
    ("death", 5, False, (200, 60, 60), SIX),
]
# Screen direction -> (dx, dy) of the nose: x right, y down (towards the camera).
POINT = {"up": (0, -1), "down": (0, 1), "left": (-1, 0), "right": (1, 0),
         "up_left": (-1, -1), "up_right": (1, -1), "down_left": (-1, 1), "down_right": (1, 1)}


def rect(img, x0, y0, x1, y1, c):
    for y in range(max(0, y0), min(img.height, y1)):
        for x in range(max(0, x0), min(img.width, x1)):
            img.set_pixel(x, y, c)


def disc(img, cx, cy, r, c):
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(cx - r) - 1, int(cx + r) + 2):
            if 0 <= x < img.width and 0 <= y < img.height and (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r:
                img.set_pixel(x, y, c)


def figure(img, ox, frame, action, colour, direction):
    dark = tuple(v // 2 for v in colour) + (255,)
    body = colour + (255,)
    outline = (20, 20, 28, 255)
    dx, dy = POINT[direction]
    lie = action == "death" and frame >= 4  # fallen over for the second half
    if lie:
        rect(img, ox + 8, FEET - 8, ox + 40, FEET, outline)
        rect(img, ox + 9, FEET - 7, ox + 39, FEET - 1, body)
        disc(img, ox + 36, FEET - 8, 5, body)
    else:
        swing = 0 if action == "idle" else int(round(3 * math.sin(frame / FRAMES * 2 * math.pi)))
        bob = (frame // 4) % 2 if action == "idle" else abs(swing) // 2
        # legs
        rect(img, ox + 18 + swing, FEET - 10, ox + 22 + swing, FEET, outline)
        rect(img, ox + 26 - swing, FEET - 10, ox + 30 - swing, FEET, outline)
        # torso and head
        top = 18 + bob
        rect(img, ox + 15, top, ox + 33, FEET - 9, outline)
        rect(img, ox + 16, top + 1, ox + 32, FEET - 10, body)
        disc(img, ox + 24, top - 6, 7, outline)
        disc(img, ox + 24, top - 6, 6, dark if dy < 0 else body)
        if dy >= 0:  # the face shows: eyes shifted the way it looks
            ex = ox + 24 + 2 * dx
            rect(img, ex - 3, top - 7, ex - 1, top - 5, (240, 240, 240, 255))
            rect(img, ex + 1, top - 7, ex + 3, top - 5, (240, 240, 240, 255))
        nx, ny = ox + 24 + 7 * dx, top + 8 + 4 * dy
        rect(img, nx - 1, ny - 1, nx + 2, ny + 2, (250, 230, 80, 255))
    # frame ticks along the top
    for i in range(frame + 1):
        img.set_pixel(ox + 4 + 2 * i, 1, (255, 255, 255, 255))


def main():
    out = os.path.join(REPO, "game", "squadfare", "assets", "sprites", "test")
    recipe = {"name": "placeholder", "cell": [CW, CH], "pixelsPerMetre": 64, "actions": []}
    with tempfile.TemporaryDirectory() as tmp:
        for name, fps, loop, colour, dirs in ACTIONS:
            folder = os.path.join(tmp, name)
            os.makedirs(folder)
            for d in dirs:
                strip = Image(CW * FRAMES, CH)
                for f in range(FRAMES):
                    figure(strip, f * CW, f, name, colour, d)
                write_png(os.path.join(folder, f"{name}_{d}.png"), strip)
            recipe["actions"].append({"name": name, "fps": fps, "loop": loop, "dir": name, "prefix": name})
        pack(recipe, tmp, out)


if __name__ == "__main__":
    main()
