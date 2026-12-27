"""
Footprint parser — converts TOML footprint spec into Wing objects.

Supported types: rect, L, T, U
All footprints are auto-centred in the 128³ grid.
"""

from __future__ import annotations
from dataclasses import dataclass


GRID_SIZE = 128
_CENTRE = GRID_SIZE // 2  # 64


@dataclass
class Wing:
    """An axis-aligned rectangular volume for one wing of a building."""
    x0: int
    y0: int
    x1: int
    y1: int
    z_top: int   # top of wall (exclusive — roof starts here)

    @property
    def cx(self) -> int:
        return (self.x0 + self.x1) // 2

    @property
    def cy(self) -> int:
        return (self.y0 + self.y1) // 2

    @property
    def half_w(self) -> int:
        return (self.x1 - self.x0) // 2

    @property
    def half_d(self) -> int:
        return (self.y1 - self.y0) // 2

    @property
    def width(self) -> int:
        return self.x1 - self.x0 + 1

    @property
    def depth(self) -> int:
        return self.y1 - self.y0 + 1


def parse_footprint(fp: dict, grid_size: int = GRID_SIZE) -> list[Wing]:
    """
    Parse a [footprint] TOML dict and return a list of Wing objects.

    Args:
        fp: dict from TOML [footprint] section
        grid_size: size of the voxel grid (default 128)

    Returns:
        list of Wing — each describes one rectangular section of the building
    """
    kind = fp.get("type", "rect")
    cx = grid_size // 2
    cy = grid_size // 2

    if kind == "rect":
        w, d, h = fp["size"]
        return [_centred_wing(cx, cy, w, d, h)]

    elif kind == "L":
        mw, md, mh = fp["main"]
        ww, wd, wh = fp["wing"]
        attach = fp.get("wing_attach", "south-east")
        return _l_footprint(cx, cy, mw, md, mh, ww, wd, wh, attach)

    elif kind == "T":
        mw, md, mh = fp["main"]
        ww, wd, wh = fp["wing"]
        attach = fp.get("wing_attach", "south")
        return _t_footprint(cx, cy, mw, md, mh, ww, wd, wh, attach)

    elif kind == "U":
        mw, md, mh = fp["main"]
        lw, ld, lh = fp["left_wing"]
        rw, rd, rh = fp["right_wing"]
        return _u_footprint(cx, cy, mw, md, mh, lw, ld, lh, rw, rd, rh)

    else:
        raise ValueError(f"Unknown footprint type: {kind!r}")


# ------------------------------------------------------------------
# Helpers
# ------------------------------------------------------------------

def _centred_wing(cx, cy, w, d, h) -> Wing:
    hw = w // 2
    hd = d // 2
    return Wing(cx - hw, cy - hd, cx - hw + w - 1, cy - hd + d - 1, h)


def _l_footprint(cx, cy, mw, md, mh, ww, wd, wh, attach) -> list[Wing]:
    """
    L-shape: main body + one wing attached at a corner.

    attach values: "north-east", "south-east", "north-west", "south-west"
      (north = -Y, south = +Y, east = +X, west = -X)
    """
    main = _centred_wing(cx, cy, mw, md, mh)

    # Position wing so it shares a corner with main
    ns, ew = attach.split("-")

    if ew == "east":
        wx0 = main.x1 + 1
        wx1 = wx0 + ww - 1
    else:  # west
        wx1 = main.x0 - 1
        wx0 = wx1 - ww + 1

    if ns == "south":
        wy0 = main.y1 - wd + 1
        wy1 = main.y1
    else:  # north
        wy0 = main.y0
        wy1 = main.y0 + wd - 1

    wing = Wing(wx0, wy0, wx1, wy1, wh)
    return [main, wing]


def _t_footprint(cx, cy, mw, md, mh, ww, wd, wh, attach) -> list[Wing]:
    """
    T-shape: main body + wing centred on one face.

    attach values: "north", "south", "east", "west"
    """
    main = _centred_wing(cx, cy, mw, md, mh)
    hw = ww // 2
    hd = wd // 2

    if attach == "south":
        wx0 = cx - hw
        wx1 = cx - hw + ww - 1
        wy0 = main.y1 + 1
        wy1 = wy0 + wd - 1
    elif attach == "north":
        wx0 = cx - hw
        wx1 = cx - hw + ww - 1
        wy1 = main.y0 - 1
        wy0 = wy1 - wd + 1
    elif attach == "east":
        wx0 = main.x1 + 1
        wx1 = wx0 + ww - 1
        wy0 = cy - hd
        wy1 = cy - hd + wd - 1
    else:  # west
        wx1 = main.x0 - 1
        wx0 = wx1 - ww + 1
        wy0 = cy - hd
        wy1 = cy - hd + wd - 1

    wing = Wing(wx0, wy0, wx1, wy1, wh)
    return [main, wing]


def _u_footprint(cx, cy, mw, md, mh, lw, ld, lh, rw, rd, rh) -> list[Wing]:
    """U-shape: main body + left wing + right wing (both extending south)."""
    main = _centred_wing(cx, cy, mw, md, mh)

    # Left wing: attached at south-west corner
    lx0 = main.x0
    lx1 = main.x0 + lw - 1
    ly0 = main.y1 + 1
    ly1 = ly0 + ld - 1
    left_wing = Wing(lx0, ly0, lx1, ly1, lh)

    # Right wing: attached at south-east corner
    rx1 = main.x1
    rx0 = main.x1 - rw + 1
    ry0 = main.y1 + 1
    ry1 = ry0 + rd - 1
    right_wing = Wing(rx0, ry0, rx1, ry1, rh)

    return [main, left_wing, right_wing]
