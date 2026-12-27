"""
Optional feature passes applied after walls and roof are built.

Each function takes (grid, ..., style) and paints directly into the grid.
"""

from __future__ import annotations
import math
from .grid import VoxelGrid
from .style import Style
from .footprint import Wing


def add_spire(grid: VoxelGrid, cx: int, cy: int, z_base: int, style: Style):
    """Cone spire + needle + tip flash."""
    height = 18
    base_r = 10
    needle_h = 15

    grid.cone_spire(cx, cy, z_base, height, base_r, style.spire_idx)

    # Diagonal rib trim lines
    for dz in range(height):
        frac = dz / height
        r = max(0, round(base_r * (1 - frac)))
        for sx, sy in [(-1, -1), (1, -1), (-1, 1), (1, 1)]:
            grid.set(cx + sx * r, cy + sy * r, z_base + dz, style.trim_idx)

    # Needle
    needle_base = z_base + height
    grid.needle(cx, cy, needle_base, needle_h, style.spire_idx)

    # Tip flash
    grid.set(cx, cy, needle_base + needle_h, style.window_idx)


def add_lantern_tower(grid: VoxelGrid, cx: int, cy: int, z_base: int,
                      radius: int, style: Style):
    """Octagonal lantern tower with windows and eave cap."""
    height = radius + 4
    z_top = z_base + height

    # Octagonal prism body
    grid.octagonal_tower(cx, cy, z_base, z_top, radius, style.wall_idx)

    # Windows on 2 levels
    for wz in [z_base + 4, z_base + height - 4]:
        grid.lantern_windows(cx, cy, wz, radius, style.window_idx)

    # Top eave cap
    grid.fill_eave_layer(cx, cy, z_top + 1, radius, radius, 4, style.roof_idx)
    grid.fill_eave_trim(cx, cy, z_top,     radius, radius, 4, style.trim_idx)
    grid.swept_corner(cx, cy, z_top + 1, radius, radius, 4, sweep_up=3,
                      idx=style.roof_idx)


def add_battlement(grid: VoxelGrid, wing: Wing, style: Style):
    """Battlement crenellations around a wing's wall top."""
    grid.battlement_ring(wing.x0, wing.y0, wing.z_top, wing.x1, wing.y1,
                         gap=style.battlement_gap, height=style.parapet_height,
                         idx=style.dressed_idx)


def add_corner_turrets(grid: VoxelGrid, wing: Wing, style: Style):
    """Small octagonal turret posts at each corner of a wing."""
    turret_r = max(3, min(wing.half_w, wing.half_d) // 5)
    turret_h = wing.z_top + style.parapet_height + 4
    corners = [
        (wing.x0, wing.y0),
        (wing.x1, wing.y0),
        (wing.x0, wing.y1),
        (wing.x1, wing.y1),
    ]
    for tx, ty in corners:
        grid.octagonal_tower(tx, ty, 0, turret_h, turret_r, style.dressed_idx)
        # Small cap
        grid.fill_floor(tx - turret_r, ty - turret_r, turret_h + 1,
                        tx + turret_r, ty + turret_r, style.roof_idx)


def add_windows(grid: VoxelGrid, wing: Wing, style: Style):
    """Evenly spaced window voxels on all 4 faces of a wing."""
    w = wing.x1 - wing.x0
    d = wing.y1 - wing.y0
    h = wing.z_top

    # Window rows at 1/3 and 2/3 of wall height
    for wz in [h // 3, (2 * h) // 3]:
        if wz < 2:
            continue

        # Front/back faces (vary X, fix Y)
        step_x = max(6, w // 4)
        for xi in range(wing.x0 + step_x, wing.x1, step_x):
            grid.set(xi, wing.y0, wz,     style.window_idx)
            grid.set(xi, wing.y0, wz + 1, style.window_idx)
            grid.set(xi, wing.y1, wz,     style.window_idx)
            grid.set(xi, wing.y1, wz + 1, style.window_idx)

        # Side faces (vary Y, fix X)
        step_y = max(6, d // 4)
        for yi in range(wing.y0 + step_y, wing.y1, step_y):
            grid.set(wing.x0, yi, wz,     style.window_idx)
            grid.set(wing.x0, yi, wz + 1, style.window_idx)
            grid.set(wing.x1, yi, wz,     style.window_idx)
            grid.set(wing.x1, yi, wz + 1, style.window_idx)
