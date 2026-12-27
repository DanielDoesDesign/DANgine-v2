# Building Generator

Reusable `.vox` building generator for Project Squadfare RTS mockups.
Buildings share a consistent art style (colour palette, roof type, trim) defined
once per **style** file, while individual building specs live in plain TOML —
no Python knowledge required.

## Quick start

```bash
cd Assets/building_generator

# Generate the example command tower
py gen.py specs/example_tower.toml

# Generate the L-shaped barracks
py gen.py specs/barracks.toml

# Custom output path
py gen.py specs/example_tower.toml -o ../models/command_tower.vox

# Batch-generate every .toml in a folder
py gen.py --batch specs/
```

Requires **Python 3.11+** (uses the built-in `tomllib`).

---

## Directory layout

```
building_generator/
├── gen.py              CLI entry point
├── vox_builder/        Python library (import or use via gen.py)
│   ├── builder.py      build_from_spec() — main API
│   ├── grid.py         VoxelGrid + primitive helpers
│   ├── footprint.py    Footprint → Wing list parser
│   ├── roof.py         Roof generators (pagoda, flat_parapet, pitched, dome)
│   ├── features.py     Optional passes (spire, lantern, windows, turrets)
│   ├── style.py        Style dataclass, loaded from styles/*.toml
│   └── writer.py       Binary .vox serialiser
├── styles/
│   └── colonial.toml   First style (command tower palette)
└── specs/
	├── example_tower.toml
	└── barracks.toml
```

---

## Spec TOML format

```toml
style = "colonial"   # must match a file in styles/

[footprint]
type = "rect"
size = [88, 88, 34]   # [width, depth, wall_height]

[roof]
type          = "pagoda"   # pagoda | flat_parapet | pitched | dome
tiers         = 3          # pagoda only
eave_overhang = 10         # pagoda only
sweep_up      = 4          # pagoda only
add_lantern   = true       # pagoda only
add_spire     = true       # pagoda only
battlement    = true       # flat_parapet only

[features]
battlement     = false
windows        = true
corner_turrets = false
```

### Footprint types

| type | required keys | description |
|------|--------------|-------------|
| `rect` | `size = [w, d, h]` | Simple rectangle, auto-centred |
| `L`    | `main=[w,d,h]`, `wing=[w,d,h]`, `wing_attach="south-east"` | L-shape; attach = `north/south-east/west` |
| `T`    | `main=[w,d,h]`, `wing=[w,d,h]`, `wing_attach="south"` | T-shape; attach = `north/south/east/west` |
| `U`    | `main=[w,d,h]`, `left_wing=[w,d,h]`, `right_wing=[w,d,h]` | U-shape, wings extend south |

### Roof types

| type | description |
|------|-------------|
| `pagoda` | Layered upswept eaves (default for colonial style) |
| `flat_parapet` | Flat cap + optional battlement crenellations |
| `pitched` | Triangular gable ridge |
| `dome` | Sphere approximation |

---

## Style TOML format

```toml
# styles/my_style.toml

[palette_indices]
wall       = 1
dressed    = 2
accent     = 3
roof       = 4
eave_under = 5
spire      = 6
trim       = 7
window     = 8

default_roof   = "pagoda"
eave_overhang  = 8
sweep_up       = 4
parapet_height = 3
battlement_gap = 4

# Optional: override palette colours (256 RGBA entries)
# [[palette]]
# [110,108,105,255],  # 1: stone base
# ...
```

If `[[palette]]` is omitted, the library uses the built-in colonial defaults.

---

## Python API

```python
from vox_builder import build_from_spec

data = build_from_spec("specs/barracks.toml")
open("barracks.vox", "wb").write(data)
```

Or use the lower-level pieces:

```python
from vox_builder import VoxelGrid, Style, parse_footprint, build_vox
from pathlib import Path

grid = VoxelGrid(128)
style = Style.load(Path("styles"), "colonial")
wings = parse_footprint({"type": "rect", "size": [64, 64, 30]})
# ... paint grid manually ...
data = build_vox(grid.as_dict(), style.palette)
```
