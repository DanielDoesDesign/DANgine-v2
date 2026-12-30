"""Builds the vehicles from the source's vehicle scenes, as the guns are built (../weapons/):
  - game/squadfare/assets/models/vehicles/<id>/<id>.obj, .mtl and a 16x16 palette .png (the game's), and
  - game/squadfare/tools/vehicles/<id>.bbmodel (Blockbench, free format: open it to edit the vehicle,
    then File > Export > OBJ over the asset).
Each primitive is a box of its bounds (cylinders round: 16 sides, the wheels; the seat's prism as a block),
coloured from its albedo_color (no material: Godot's default white). Metres, the source's space: the
vehicle drives along -Z, +Y up.
Usage: python build_vehicles.py [source root]   (default: the reference copy)"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "weapons"))
from build_guns import build  # noqa: E402
from tscn_guns import gun  # noqa: E402

ASSETS = HERE.parents[1] / "assets" / "models" / "vehicles"
VEHICLES = {
    "bike": "gameplay/vehicles/bike_as_physics.tscn",  # what Flatland and Riverlands place
}

if __name__ == "__main__":
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(r"C:\softdev\reference\squadfare")
    for vid, rel in VEHICLES.items():
        parts, colours = build(vid, gun(root / rel), assets=ASSETS, bb_dir=HERE,
                                credit="game/squadfare/tools/vehicles/build_vehicles.py from the source's vehicle scene",
                                round_parts=True)
        print(f"{vid}: {parts} parts, {colours} colours")
