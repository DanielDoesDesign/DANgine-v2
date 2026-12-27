"""
builder.py — top-level build_from_spec() function.

Ties footprint + style + features together, then serialises to .vox bytes.
"""

from __future__ import annotations
import tomllib
from pathlib import Path

from .grid import VoxelGrid
from .style import Style
from .footprint import parse_footprint
from .roof import build_roof
from .features import add_battlement, add_corner_turrets, add_windows
from .writer import build_vox


# Resolve paths relative to this file's location
_THIS_DIR = Path(__file__).parent.parent  # Assets/building_generator/


def build_from_spec(spec_path: str | Path) -> bytes:
    """
    Load a TOML building spec, build geometry, serialise to .vox bytes.

    Args:
        spec_path: path to the .toml spec file

    Returns:
        Raw .vox file bytes ready to write to disk
    """
    spec_path = Path(spec_path)
    with open(spec_path, "rb") as f:
        spec = tomllib.load(f)

    # Style
    style_name = spec.get("style", "colonial")
    styles_dir = _THIS_DIR / "styles"
    style = Style.load(styles_dir, style_name)

    # Grid
    grid = VoxelGrid(size=128)

    # Footprint → wings
    fp_data = spec.get("footprint", {"type": "rect", "size": [64, 64, 30]})
    wings = parse_footprint(fp_data)

    # Build walls for each wing
    for wing in wings:
        _build_walls(grid, wing, style)

    # Roof
    roof_spec = spec.get("roof", {})
    build_roof(grid, wings, style, roof_spec)

    # Optional features (applied after roof so they can stack on top)
    feat = spec.get("features", {})
    for wing in wings:
        if feat.get("battlement") and roof_spec.get("type", style.default_roof) != "flat_parapet":
            # flat_parapet handles battlement internally; skip double-apply
            pass  # battlement already applied by pagoda; explicit flag respected by flat_parapet
        if feat.get("corner_turrets"):
            add_corner_turrets(grid, wing, style)
        if feat.get("windows"):
            add_windows(grid, wing, style)

    return build_vox(grid.as_dict(), style.palette)


# ------------------------------------------------------------------
# Internal helpers
# ------------------------------------------------------------------

def _build_walls(grid: VoxelGrid, wing, style: Style):
    """Fill the hollow wall shell for a wing from Z=0 to wing.z_top."""
    # Ground plinth (2 voxels below wall base)
    plinth_inset = 4
    grid.fill_box(wing.x0 - plinth_inset, wing.y0 - plinth_inset, 0,
                  wing.x1 + plinth_inset, wing.y1 + plinth_inset, 4,
                  style.wall_idx)

    # Step up to main floor
    grid.fill_box(wing.x0, wing.y0, 5, wing.x1, wing.y1, 8, style.wall_idx)

    # Wall shell
    for z in range(9, wing.z_top):
        grid.fill_ring(wing.x0, wing.y0, z, wing.x1, wing.y1, 4, style.dressed_idx)
        grid.fill_ring(wing.x0, wing.y0, z, wing.x1, wing.y1, 1, style.accent_idx)

    # Step detail on ground floor faces
    for z in range(5, 9):
        grid.fill_ring(wing.x0, wing.y0, z, wing.x1, wing.y1, 2, style.dressed_idx)
