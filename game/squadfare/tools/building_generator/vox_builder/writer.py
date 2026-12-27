"""
Binary .vox serialiser — MagicaVoxel format v200.

Only function callers need: build_vox(grid_dict, palette) -> bytes
where grid_dict is {(x,y,z): idx} and palette is a list of 256 (r,g,b,a) tuples.
"""

import struct


def _chunk(tag: str, content: bytes, children: bytes = b"") -> bytes:
    tag_bytes = tag.encode("ascii")
    return tag_bytes + struct.pack("<II", len(content), len(children)) + content + children


def build_vox(grid: dict, palette: list, size: int = 128) -> bytes:
    """
    Serialise a voxel grid to .vox bytes.

    Args:
        grid: {(x,y,z): palette_index}  palette_index in 1-255
        palette: list of 256 (r,g,b,a) tuples; index 0 is ignored (transparent)
        size: grid dimension (default 128; used for SIZE chunk)
    """
    # SIZE chunk
    size_data = struct.pack("<III", size, size, size)
    size_chunk = _chunk("SIZE", size_data)

    # XYZI chunk
    vox_list = sorted(grid.items())
    xyzi_data = struct.pack("<I", len(vox_list))
    for (x, y, z), idx in vox_list:
        xyzi_data += struct.pack("<BBBB", x, y, z, idx)
    xyzi_chunk = _chunk("XYZI", xyzi_data)

    # RGBA palette chunk
    # MagicaVoxel stores indices 1-255 in order, then index 0 last.
    rgba_data = b""
    for i in range(1, 256):
        r, g, b, a = palette[i]
        rgba_data += struct.pack("<BBBB", r, g, b, a)
    r, g, b, a = palette[0]
    rgba_data += struct.pack("<BBBB", r, g, b, a)
    rgba_chunk = _chunk("RGBA", rgba_data)

    main_children = size_chunk + xyzi_chunk + rgba_chunk
    main_chunk = _chunk("MAIN", b"", main_children)

    header = b"VOX " + struct.pack("<I", 200)
    return header + main_chunk
