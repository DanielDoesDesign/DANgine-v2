# Particles (`dangine_particles`)

An opt-in engine module (`engine/modules/particles`): sprite particles in one pool the game keeps,
simulated in the fixed tick and drawn between ticks at blended positions. They are not entities. The
sprite batch has no blending, so particles and trails fade in an ordered 4 x 4 dither (all pixels,
then 3/4, 1/2, 1/4) and keep the texel look.

There are two ways to make particles:

- **Bursts** (`BurstSpec`, in code): a one-off throw from a point, such as impact dust or an explosion.
- **Effects** (`EffectSpec`, data): emitters that play over time, at a point or on an entity, such as
  a disc's trail or a grenade's sparks. The studio's Effects tab edits them.

```cpp
ParticleSystem particles;
registerParticles(particles);                       // the watches and commands below
particles.define({.name = "spark", .count = 12});   // a burst
particles.burst("spark", where, floorHeight);
if (EffectPtr fx = effect("disc_trail")) particles.attach(entity, fx); // an effect on an entity
particles.follow(registry, dt);                     // each tick: attached effects track their entities
particles.update(dt);                               // each tick: emit, move, age
particles.draw(renderer, frame.alpha);              // after the level, with its camera
particles.clear();                                  // a level load: every particle and every effect
```

## Bursts

A `BurstSpec` gives:

- the count;
- a speed range in a cone of `spread` degrees round a direction (180: every way);
- a life range;
- the size and the colour, each from start to end;
- gravity and drag;
- when it starts to fade;
- its bounce off a floor height.

`burst(name, at, floor)` throws one. The pool is capped by `cap` (4096).

## Effects

An effect is a list of emitters plus a `duration`: how long it emits once started (0: until stopped
or until its entity is gone). When it stops, its particles live out their lives.

Each emitter has:

| Field | What |
|---|---|
| `rate`, `burst` | particles a second while it plays; particles at once when it starts |
| `shape`, `radius`, `surface` | `point`; `sphere` (in the ball, or on its surface); `disc` (a flat round, level in the effect's frame: in it, or on its rim). On a surface or rim with `spread` 180, particles are thrown outwards |
| `direction`, `spread` | the throw direction in the effect's frame, and the cone round it (degrees; 180: every way) |
| `speed` [min, max] | m/s |
| `inherit` | the share of the effect's own velocity (an attached entity's movement) added to each particle |
| `orbit` [min, max] | turns a second round the vertical through where the particle was thrown from |
| `life` [min, max] | seconds |
| `gravity`, `drag` | m/s² down; speed lost a second (`v *= 1 - drag dt`) |
| `size`, `size_curve` | metres across, times the curve over the life (keys `[t, value]`; none: 1) |
| `colour` | a gradient over the life (keys `{t, colour}`; none: white) |
| `fade_from` | the share of the life after which the particle dithers out (1: never) |
| `trail_time`, `trail_size`, `trail_colour` | a trail of the particle's past positions spanning `trail_time` seconds (0: none), drawn as dots that shrink from `trail_size` to nothing at the tail. The colour's alpha sets how solid the head is in dither steps; the tail thins out |

**The effect's frame.** It is +Z forward, turned by a yaw as `Transform::yawDeg`. An attached
effect takes its entity's yaw, so a disc's spray points along the disc's heading.

**Files.** Effects are `assets/effects/<name>.json`, loaded on first use. They are read from the
source tree when the game sets one (`setSourceAssets`), as the data tables are, and otherwise from
next to the executable.

The API:

- `effect(name)` gives the shared, immutable spec (null if it is missing or broken; logged).
- `setEffect` replaces it in memory (the studio's edits).
- `saveEffect` writes it to both places.
- `reloadEffect` reads the file again.
- `effectsVersion()` is bumped by every change.

```json
{
  "name": "grenade_sparks",
  "duration": 0.0,
  "emitters": [
    { "name": "sparks", "rate": 65, "direction": [0, 1, 0], "spread": 16.2, "speed": [2, 9.58],
      "inherit": 0.855, "orbit": [0.773, 2], "life": [0.2, 0.2], "gravity": 9.8, "size": 0.01,
      "colour": [{"t": 0, "colour": [1, 0.8, 0, 1]}], "fade_from": 1 }
  ]
}
```

**Playing an effect.** Two ways:

- **At a point:** `start(effect, at, velocity, yawDeg)` returns an id (never 0). Use `move` to change
  where it is, `stop` to end it, and `playing` to check it.
- **On an entity:** `attach(entity, effect, offset)`. Each tick, `follow(registry, dt)` moves the
  effect to the entity's `Transform`, gives it the entity's velocity from tick to tick and its yaw,
  and stops it when the entity is gone or loses its `Transform`.

## The Effects tab

`dangine_particles_editor` (`effects_editor.h`) is a library beside the module. Games link it only in
their editor layer, since it brings ImPlot. `registerEffectsEditor()` gives the studio its **Effects**
tab (`studio_workspace.h`), which has three panels:

- **Effects:** the list, and New, Duplicate, Save and Reload. An unsaved effect is marked `*`.
- **Preview:** a bench (`docs/editor/bench.md`), the same view as the Mockup's. The effect plays on
  a dummy (a small white box, a line down to the ground, its heading a short bar) that stands, circles
  or flies, at a speed. The bench gives the camera (perspective, or isometric in 45° steps), Grid,
  Markers, and **Game pixels** and **Match game**: the game camera's angles and zoom at the world's
  texels, upscaled as the game does, so an effect looks as it will in play. It opens matched to the
  game. The particles are drawn exactly as the game draws them, `ParticleSystem::draw` through the
  sprites stage with the real dither, as the bench's overlay. It renders only while the tab shows (the
  studio's `StudioEffects::render` hook).
- **Performance:** the frame rate and frame times (`frameGraph`, `editor/frame_graph.h`, as the
  engine's F1 overlay), the preview's own CPU time (step and draw, with a peak to reset) and its
  particle counts, for benchmarking heavy effects.
- **Effect:** the duration, the emitters (add, duplicate, remove) and the selected emitter's fields.
  The size curve is an ImPlot plot: drag a key, double-click to add one, right-click one to remove it.
  The colour gradient is a bar with its keys.

Every edit applies at once (`setEffect`), so the game's next use of the effect plays it. Save writes
the file to the source tree and next to the executable.

Commands for MCP:

- `ed_tab effects` opens the tab.
- `ed_effect [<name>] [standing|circling|flying] [side|top|iso] [probe]` opens an effect and sets its
  preview (side and top: the bench's perspective camera from the side or above; iso: isometric). Without
  a name, the open effect plays on. `probe` draws the next frame without grid or markers, reads it back,
  and reports the pixels that differ from the background: the particles and the dummy.
- `ed_effects` describes the open effect, its emitters, the preview's counts and its sub-viewport (size,
  renders, sprites drawn).

## Watches and commands

- **Watches:**
  - `pt_count`: particles alive;
  - `pt_spawned`: particles made since start;
  - `pt_drawn`: particles drawn by the last frame;
  - `pt_effects`: effects playing;
  - `pt_trail_dots`: trail dots drawn by the last frame.
- **Commands:**
  - `pt_burst <name> x y z [floor]`
  - `pt_list` (bursts)
  - `pt_play <effect> x y z [yaw]` (prints the id)
  - `pt_stop <id|all>`
  - `pt_effect_list`
  - `pt_clear`
