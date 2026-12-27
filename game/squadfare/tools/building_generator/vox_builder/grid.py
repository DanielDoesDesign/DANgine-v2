"""
VoxelGrid — dict-backed {(x,y,z): palette_index} with primitive helpers.

All geometry primitives ported from gen_building.py and made reusable.
"""

import math


class VoxelGrid:
    def __init__(self, size: int = 128):
        self.size = size
        self._data: dict = {}

    # ------------------------------------------------------------------
    # Core
    # ------------------------------------------------------------------

    def set(self, x: int, y: int, z: int, idx: int = 1):
        if 0 <= x < self.size and 0 <= y < self.size and 0 <= z < self.size:
            self._data[(x, y, z)] = idx

    def get(self, x: int, y: int, z: int) -> int:
        return self._data.get((x, y, z), 0)

    def as_dict(self) -> dict:
        return dict(self._data)

    def merge(self, other: "VoxelGrid", offset: tuple = (0, 0, 0)):
        """Merge another grid into this one, applying (dx, dy, dz) offset."""
        dx, dy, dz = offset
        for (x, y, z), idx in other._data.items():
            self.set(x + dx, y + dy, z + dz, idx)

    def __len__(self):
        return len(self._data)

    # ------------------------------------------------------------------
    # Primitives
    # ------------------------------------------------------------------

    def fill_box(self, x0, y0, z0, x1, y1, z1, idx=1):
        """Solid axis-aligned box."""
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                for z in range(z0, z1 + 1):
                    self.set(x, y, z, idx)

    def fill_ring(self, x0, y0, z, x1, y1, thickness, idx=1):
        """Hollow rectangle shell at height z."""
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                if (x < x0 + thickness or x > x1 - thickness or
                        y < y0 + thickness or y > y1 - thickness):
                    self.set(x, y, z, idx)

    def fill_floor(self, x0, y0, z, x1, y1, idx=1):
        """Solid slab at height z."""
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                self.set(x, y, z, idx)

    def fill_eave_layer(self, cx, cy, z, half_w, half_d, overhang, idx=1):
        """
        Solid filled rectangle representing an eave slab.
        half_w/half_d = half-extents of the tower body at this level;
        overhang = how far eave sticks out beyond body.
        """
        x0 = cx - half_w - overhang
        x1 = cx + half_w + overhang
        y0 = cy - half_d - overhang
        y1 = cy + half_d + overhang
        self.fill_floor(x0, y0, z, x1, y1, idx)

    def fill_eave_trim(self, cx, cy, z, half_w, half_d, overhang, idx=1):
        """Single-voxel border around eave edge (decorative fascia)."""
        x0 = cx - half_w - overhang
        x1 = cx + half_w + overhang
        y0 = cy - half_d - overhang
        y1 = cy + half_d + overhang
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                if x == x0 or x == x1 or y == y0 or y == y1:
                    self.set(x, y, z, idx)

    def swept_corner(self, cx, cy, z, half_w, half_d, overhang, sweep_up, idx=1):
        """
        Upswept eave corners: raise corner voxels by sweep_up.
        Fills a triangular wedge at each corner, stepping up from the eave edge.
        """
        for sx, sy in [(-1, -1), (1, -1), (-1, 1), (1, 1)]:
            for step in range(overhang + 1):
                frac = step / max(overhang, 1)
                rise = round(frac * sweep_up)
                arm = overhang - step
                px = cx + sx * (half_w + arm)
                py = cy + sy * (half_d + arm)
                for dz in range(rise + 1):
                    self.set(px, py, z + dz, idx)
                for k in range(arm + 1):
                    self.set(cx + sx * (half_w + k), cy + sy * (half_d + arm), z + rise, idx)
                    self.set(cx + sx * (half_w + arm), cy + sy * (half_d + k), z + rise, idx)

    def octagonal_tower(self, cx, cy, z0, z1, radius, idx=1):
        """Solid octagonal prism (diagonal corners cut)."""
        cut = radius // 3
        for z in range(z0, z1 + 1):
            for x in range(cx - radius, cx + radius + 1):
                for y in range(cy - radius, cy + radius + 1):
                    dx = abs(x - cx)
                    dy = abs(y - cy)
                    if dx <= radius and dy <= radius and dx + dy <= radius + radius - cut:
                        self.set(x, y, z, idx)

    def cone_spire(self, cx, cy, z_base, height, base_r, idx=1):
        """Tapered square spire."""
        for dz in range(height):
            frac = dz / height
            r = max(0, round(base_r * (1 - frac)))
            for x in range(cx - r, cx + r + 1):
                for y in range(cy - r, cy + r + 1):
                    self.set(x, y, z_base + dz, idx)

    def needle(self, cx, cy, z_base, height, idx=1):
        """Single-voxel-wide needle on top of spire."""
        for dz in range(height):
            self.set(cx, cy, z_base + dz, idx)

    def battlement_ring(self, x0, y0, z, x1, y1, gap=3, height=3, idx=1):
        """Merlons around a parapet."""
        self.fill_ring(x0, y0, z, x1, y1, 1, idx)
        perimeter = []
        for x in range(x0, x1 + 1):
            perimeter.append((x, y1))
        for y in range(y1 - 1, y0 - 1, -1):
            perimeter.append((x1, y))
        for x in range(x1 - 1, x0 - 1, -1):
            perimeter.append((x, y0))
        for y in range(y0 + 1, y1 + 1):
            perimeter.append((x0, y))
        for i, (px, py) in enumerate(perimeter):
            if (i // gap) % 2 == 0:
                for dz in range(height):
                    self.set(px, py, z + 1 + dz, idx)

    def lantern_windows(self, cx, cy, z, radius, idx=1):
        """8-facet octagonal lantern windows."""
        for angle_step in range(8):
            ang = angle_step * math.pi / 4
            wx = cx + round(radius * math.cos(ang))
            wy = cy + round(radius * math.sin(ang))
            self.set(wx, wy, z, idx)
