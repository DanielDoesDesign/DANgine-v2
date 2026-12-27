"""
Roof generators — each takes (grid, wings, style, roof_spec) and paints into grid.

Supported types: pagoda, flat_parapet, pitched, dome
"""

from __future__ import annotations
import math
from .grid import VoxelGrid
from .style import Style
from .footprint import Wing


def build_roof(grid: VoxelGrid, wings: list[Wing], style: Style, roof_spec: dict):
    """Dispatch to the correct roof builder based on roof_spec['type']."""
    kind = roof_spec.get("type", style.default_roof)
    if kind == "pagoda":
        build_pagoda(grid, wings, style, roof_spec)
    elif kind == "flat_parapet":
        build_flat_parapet(grid, wings, style, roof_spec)
    elif kind == "pitched":
        build_pitched(grid, wings, style, roof_spec)
    elif kind == "dome":
        build_dome(grid, wings, style, roof_spec)
    else:
        raise ValueError(f"Unknown roof type: {kind!r}")


# ------------------------------------------------------------------
# Pagoda (layered eaves)
# ------------------------------------------------------------------

def build_pagoda(grid: VoxelGrid, wings: list[Wing], style: Style, spec: dict):
    """
    Layered eave pagoda roof.  Supports tiers, overhang, sweep_up, and optional
    lantern cap + spire (delegated to features.py by builder.py).

    This function handles wall-top battlement + 3 eave tiers.
    For each wing independently, scaled to wing size.
    """
    from .features import add_spire, add_lantern_tower

    tiers       = spec.get("tiers", 3)
    base_ovh    = spec.get("eave_overhang", style.eave_overhang)
    sweep_up    = spec.get("sweep_up", style.sweep_up)
    add_lantern = spec.get("add_lantern", False)
    add_spire_  = spec.get("add_spire", False)

    for wing in wings:
        z = wing.z_top
        hw = wing.half_w
        hd = wing.half_d
        cx = wing.cx
        cy = wing.cy

        # Battlement parapet at wall top
        grid.battlement_ring(wing.x0, wing.y0, z, wing.x1, wing.y1,
                             gap=style.battlement_gap, height=style.parapet_height,
                             idx=style.dressed_idx)
        z += style.parapet_height + 1

        # Shrink half-extents per tier so tiers step inward
        tier_hw = hw
        tier_hd = hd
        shrink = max(4, (hw) // (tiers + 1))

        for tier in range(tiers):
            ovh = max(3, base_ovh - tier * 2)
            # Eave slab (3 voxels thick, stepping in each row)
            for dz in range(3):
                grid.fill_eave_layer(cx, cy, z + dz, tier_hw, tier_hd,
                                     ovh - dz, style.roof_idx)
            # Underside trim
            grid.fill_eave_trim(cx, cy, z - 1, tier_hw, tier_hd, ovh,
                                style.eave_underside_idx)
            # Upswept corners
            grid.swept_corner(cx, cy, z, tier_hw, tier_hd, ovh,
                               sweep_up, style.roof_idx)
            # Gold trim line
            grid.fill_eave_trim(cx, cy, z + 3, tier_hw, tier_hd, ovh - 3,
                                style.trim_idx)
            z += 4

            # Inset walls between tiers
            if tier < tiers - 1:
                tier_hw -= shrink
                tier_hd -= shrink
                next_z = z + max(6, hw // tiers)
                for wz in range(z, next_z):
                    grid.fill_ring(cx - tier_hw, cy - tier_hd, wz,
                                   cx + tier_hw, cy + tier_hd,
                                   3, style.dressed_idx)
                    grid.fill_ring(cx - tier_hw, cy - tier_hd, wz,
                                   cx + tier_hw, cy + tier_hd,
                                   1, style.accent_idx)
                z = next_z

        # Optional lantern + spire (for tallest/primary wing only)
        if wing is wings[0]:
            if add_lantern:
                lantern_r = max(6, tier_hw - shrink)
                add_lantern_tower(grid, cx, cy, z, lantern_r, style)
                z += lantern_r + 4

            if add_spire_:
                add_spire(grid, cx, cy, z, style)


# ------------------------------------------------------------------
# Flat parapet
# ------------------------------------------------------------------

def build_flat_parapet(grid: VoxelGrid, wings: list[Wing], style: Style, spec: dict):
    """Flat roof cap with optional battlement crenellations."""
    add_batt = spec.get("battlement", True)

    for wing in wings:
        z = wing.z_top
        # Flat cap slab (2 voxels thick)
        grid.fill_floor(wing.x0, wing.y0, z,     wing.x1, wing.y1, style.roof_idx)
        grid.fill_floor(wing.x0, wing.y0, z + 1, wing.x1, wing.y1, style.dressed_idx)
        z += 2

        if add_batt:
            grid.battlement_ring(wing.x0, wing.y0, z, wing.x1, wing.y1,
                                 gap=style.battlement_gap,
                                 height=style.parapet_height,
                                 idx=style.dressed_idx)


# ------------------------------------------------------------------
# Pitched (gable ridge)
# ------------------------------------------------------------------

def build_pitched(grid: VoxelGrid, wings: list[Wing], style: Style, spec: dict):
    """Simple triangular gable pitched roof along the long axis."""
    for wing in wings:
        z = wing.z_top
        w = wing.x1 - wing.x0 + 1
        d = wing.y1 - wing.y0 + 1

        # Ridge runs along the longer axis
        if w >= d:
            half = d // 2
            for step in range(half + 1):
                row_z = z + step
                grid.fill_floor(wing.x0, wing.y0 + step, row_z,
                                wing.x1, wing.y1 - step, style.roof_idx)
        else:
            half = w // 2
            for step in range(half + 1):
                row_z = z + step
                grid.fill_floor(wing.x0 + step, wing.y0, row_z,
                                wing.x1 - step, wing.y1, style.roof_idx)


# ------------------------------------------------------------------
# Dome
# ------------------------------------------------------------------

def build_dome(grid: VoxelGrid, wings: list[Wing], style: Style, spec: dict):
    """Sphere approximation centred on each wing."""
    for wing in wings:
        cx = wing.cx
        cy = wing.cy
        z_base = wing.z_top
        radius = min(wing.half_w, wing.half_d)

        for dz in range(radius + 1):
            frac = dz / radius
            r_slice = round(radius * math.sqrt(max(0.0, 1.0 - frac * frac)))
            for x in range(cx - r_slice, cx + r_slice + 1):
                for y in range(cy - r_slice, cy + r_slice + 1):
                    if (x - cx) ** 2 + (y - cy) ** 2 <= r_slice ** 2:
                        grid.set(x, y, z_base + dz, style.roof_idx)
