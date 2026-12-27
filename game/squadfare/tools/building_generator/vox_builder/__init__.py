"""vox_builder — reusable .vox building generator library."""

from .builder import build_from_spec
from .grid import VoxelGrid
from .style import Style
from .footprint import Wing, parse_footprint
from .writer import build_vox

__all__ = [
    "build_from_spec",
    "VoxelGrid",
    "Style",
    "Wing",
    "parse_footprint",
    "build_vox",
]
