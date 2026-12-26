"""The tile sidecar (<name>.tiles): DANgine's binary tile grid, written by export_maps.py, read by
the engine's tiles module (step 8). Format (port/AGENTS.md, little-endian):

    char[4] "DGTL"; u32 version = 1; u32 width; u32 height     tiles, x across, z down
    i16 level[w*h]       height of the tile's base in 0.5 m steps
    u8  preset[w*h]      0 flat .. 7 middle (TileData.gd presets order)
    u8  rotation[w*h]    0..3, as TileData.get_rotated
    u8  material[w*h]    material_id; 0 = vertex colour
    u8  color[w*h*3]     vertex colour RGB (used when material is 0)

Arrays are row-major (z, then x): index = z * width + x. Stdlib only.
"""

import struct
import sys
from array import array

MAGIC = b"DGTL"
VERSION = 1
HEADER = struct.Struct("<4sIII")
PRESETS = ("flat", "peak", "slope", "inner", "outer", "top", "bottom", "middle")
BYTES_PER_TILE = 2 + 1 + 1 + 1 + 3


class TileGrid:
    """A width x height tile grid as flat row-major arrays (index = z * width + x)."""

    def __init__(self, width, height):
        n = width * height
        self.width = width
        self.height = height
        self.level = array("h", bytes(2 * n))
        self.preset = bytearray(n)
        self.rotation = bytearray(n)
        self.material = bytearray(n)
        self.color = bytearray(3 * n)

    def tile(self, x, z):
        """One tile as a dict, for checks and debugging."""
        i = z * self.width + x
        return {"level": self.level[i], "preset": self.preset[i], "rotation": self.rotation[i],
                "material": self.material[i], "color": tuple(self.color[3 * i:3 * i + 3])}

    def __eq__(self, other):
        return (isinstance(other, TileGrid) and self.width == other.width and self.height == other.height
                and self.level == other.level and self.preset == other.preset
                and self.rotation == other.rotation and self.material == other.material
                and self.color == other.color)


def file_size(width, height):
    return HEADER.size + width * height * BYTES_PER_TILE


def to_bytes(grid):
    levels = array("h", grid.level)
    if sys.byteorder != "little":
        levels.byteswap()
    return b"".join((HEADER.pack(MAGIC, VERSION, grid.width, grid.height), levels.tobytes(),
                     bytes(grid.preset), bytes(grid.rotation), bytes(grid.material), bytes(grid.color)))


def from_bytes(data):
    """Parse a sidecar; raises ValueError on a bad header, size or value."""
    if len(data) < HEADER.size:
        raise ValueError("sidecar shorter than its header")
    magic, version, width, height = HEADER.unpack_from(data, 0)
    if magic != MAGIC:
        raise ValueError(f"bad magic {magic!r}")
    if version != VERSION:
        raise ValueError(f"unsupported version {version}")
    if len(data) != file_size(width, height):
        raise ValueError(f"size {len(data)} != {file_size(width, height)} for {width}x{height}")
    n = width * height
    grid = TileGrid(width, height)
    at = HEADER.size
    grid.level = array("h")
    grid.level.frombytes(data[at:at + 2 * n])
    if sys.byteorder != "little":
        grid.level.byteswap()
    at += 2 * n
    grid.preset = bytearray(data[at:at + n]); at += n
    grid.rotation = bytearray(data[at:at + n]); at += n
    grid.material = bytearray(data[at:at + n]); at += n
    grid.color = bytearray(data[at:at + 3 * n])
    if max(grid.preset, default=0) >= len(PRESETS):
        raise ValueError("preset out of range")
    if max(grid.rotation, default=0) > 3:
        raise ValueError("rotation out of range")
    return grid


def write(path, grid):
    with open(path, "wb") as f:
        f.write(to_bytes(grid))


def read(path):
    with open(path, "rb") as f:
        return from_bytes(f.read())
