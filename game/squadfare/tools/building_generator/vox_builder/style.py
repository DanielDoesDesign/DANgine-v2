"""
Style dataclass — loaded from styles/<name>.toml.

Defines the colour palette indices and default geometry parameters
for a building style. Individual specs can override per-building values.
"""

from __future__ import annotations
import tomllib
from dataclasses import dataclass, field
from pathlib import Path


# Default colonial palette — matches gen_building.py exactly.
_DEFAULT_PALETTE: list[tuple] = [(0, 0, 0, 0)] * 256


def _make_default_palette() -> list[tuple]:
    p = [(0, 0, 0, 0)] * 256
    defs = [
        (1,  110, 108, 105),   # stone base
        (2,  165, 162, 156),   # dressed stone
        (3,   55,  52,  50),   # dark accent
        (4,  178,  82,  52),   # roof tile
        (5,  140,  90,  42),   # eave underside/shadow
        (6,  100, 120, 148),   # spire metal
        (7,  210, 188,  90),   # gold trim
        (8,  240, 180,  60),   # window glow
    ]
    for idx, r, g, b in defs:
        p[idx] = (r, g, b, 255)
    return p


@dataclass
class Style:
    # Palette index aliases
    wall_idx: int = 1
    dressed_idx: int = 2
    accent_idx: int = 3
    roof_idx: int = 4
    eave_underside_idx: int = 5
    spire_idx: int = 6
    trim_idx: int = 7
    window_idx: int = 8

    # Geometry defaults
    default_roof: str = "pagoda"
    eave_overhang: int = 8
    sweep_up: int = 4
    parapet_height: int = 3
    battlement_gap: int = 4

    # 256-entry RGBA palette
    palette: list = field(default_factory=_make_default_palette)

    # ------------------------------------------------------------------

    @classmethod
    def load(cls, styles_dir: Path, name: str) -> "Style":
        """Load a style from styles/<name>.toml."""
        path = styles_dir / f"{name}.toml"
        if not path.exists():
            raise FileNotFoundError(f"Style not found: {path}")

        with open(path, "rb") as f:
            data = tomllib.load(f)

        style = cls()

        # Palette indices
        pi = data.get("palette_indices", {})
        if "wall"       in pi: style.wall_idx          = pi["wall"]
        if "dressed"    in pi: style.dressed_idx        = pi["dressed"]
        if "accent"     in pi: style.accent_idx         = pi["accent"]
        if "roof"       in pi: style.roof_idx           = pi["roof"]
        if "eave_under" in pi: style.eave_underside_idx = pi["eave_under"]
        if "spire"      in pi: style.spire_idx          = pi["spire"]
        if "trim"       in pi: style.trim_idx           = pi["trim"]
        if "window"     in pi: style.window_idx         = pi["window"]

        # Geometry
        if "default_roof"    in data: style.default_roof    = data["default_roof"]
        if "eave_overhang"   in data: style.eave_overhang   = data["eave_overhang"]
        if "sweep_up"        in data: style.sweep_up        = data["sweep_up"]
        if "parapet_height"  in data: style.parapet_height  = data["parapet_height"]
        if "battlement_gap"  in data: style.battlement_gap  = data["battlement_gap"]

        # Optional palette override
        if "palette" in data:
            raw = data["palette"]
            pal = _make_default_palette()
            for i, entry in enumerate(raw):
                if i >= 256:
                    break
                if isinstance(entry, list) and len(entry) >= 3:
                    r, g, b = entry[0], entry[1], entry[2]
                    a = entry[3] if len(entry) > 3 else 255
                    pal[i] = (r, g, b, a)
            style.palette = pal

        return style
