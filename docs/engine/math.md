# Math helpers

`engine/include/dangine/math.h`, namespace `dangine::math`: small helpers on GLM that the engine,
its modules and the games share. CLAUDE.md's rule: use these (then GLM itself) before writing your
own. A helper that is missing goes in here, with a test in `tests/test_math.cpp`.

## The ground plane

The world is y-up; "on the ground" means x and z.

| Helper | What it gives |
|---|---|
| `flat(v)` | `(x, z)` of a point or direction |
| `unflat(p, y)` | back to 3D at height `y` |
| `flatLength(v)`, `flatDistance(a, b)` | length and distance across the ground, height ignored |

## Angles

Radians unless the name ends in `Deg`.

| Helper | What it gives |
|---|---|
| `wrapAngle(a)`, `wrapAngleDeg(a)` | to (-pi, pi] / (-180, 180] |
| `angleDelta(from, to)` | the shortest signed turn |
| `approach(from, to, step)` | towards `to` by at most `step` |
| `approachAngle(from, to, step)`, `lerpAngle(from, to, t)` | the same for angles, the short way round |

## The two yaw conventions

The code uses two, and these name them:

| Convention | Helpers | Used by |
|---|---|---|
| **View yaw**: radians, 0 looks down -Z, positive turns left | `viewYaw(dir)`, `viewPitch(dir)`, `viewDir(yaw, pitch)` | `Camera::yaw` / `pitch`, a body's facing |
| **Heading**: degrees, 0 faces +Z, 90 faces +X | `headingDeg(dir)` (3D or ground `vec2`), `headingDir(deg)` | `Transform::yawDeg`, models, sprites |

## Rectangles on the ground

`Rect2 { min, max }` on x / z:
- `centred(centre, half)` makes one;
- `centre()` and `size()` describe it;
- `contains(p)`, `inside(outer)` and `overlaps(other)` test it (touching edges don't overlap);
- `distanceTo(p)` gives the metres to it (0 inside);
- `grown(by)` makes a bigger one.

Squadfare's building footprints and placement checks use it.

## Grid cells

`cellOf(p, cell, origin)` gives the cell holding a ground point. `cellCentre(c, cell, origin)` gives
that cell's middle, and `snapToCell(p, cell, origin)` moves a point to the middle of its cell.
Tiles, occupancy cells and placement snapping all use these.
