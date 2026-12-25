# Animation, rigs and cutscenes {#animation}

Keyframe animation on named bones, rigs made in Blockbench, and scripted sequences for cutscenes.
All of it is in the engine and game-agnostic: a clip only knows bone names, and a cutscene only
knows prefabs and models by name.

## Clips (`anim.h`, `engine/src/anim/anim.cpp`)

- **Tracks** of keys with easing: linear, step, Catmull-Rom through the neighbouring keys, and the
  usual ease curves. Two keys at the same time make a jump.
- A **Clip** is a set of channels, one per bone name (position, rotation, scale), plus timed
  **events** (`{time, name, value}`).
- A **ClipPlayer** runs one clip: loop, once or hold, at a speed, and fires the events it passes in
  order, across loop wraps too.

## Blockbench rigs (`bbmodel.h`, `engine/src/anim/bbmodel.cpp`)

`loadBbmodel` reads Blockbench's own `.bbmodel` project file into a `Rig`: bones from the outliner,
cubes and meshes per bone, textures, and every animation as a Clip. The effects animator's keyframes
become clip events. We parse `.bbmodel` directly rather than going through glTF, because glTF has
no events and nlohmann-json was already there. `loadBbmodelClips` loads an animation-only library.

**Rules every Blockbench file follows** (checked by `tools/blockbench/scripts/validate.mjs`):
- 16 px per metre. +Y up, and the front faces -Z.
- **Rotation order:** Blockbench shows bones with three.js Euler order `ZYX`, so R = Rz · Ry · Rx (X
  turns first). Keyframe values are used as stored, with no sign flips. `eulerRotation` implements
  this.
- **Weapons:** one outermost bone named `grip` (the hand, origin `[0,0,0]`) holds every cube. Held
  weapons point up +Y; the crossbow and arrows point forward along -Z.
- **Attack clips** move only `grip`, in the view-model frame (x right, y up, -z away from the
  player). They mark the moment of impact with an event named `hit`, and ranged attacks the moment
  of the shot with `release`. The game lands blows on those events.

## Rigs on entities (`rigs.h`)

`setRig(scene, e, path)` gives an entity a `RigVisual` (drawn at its transform, lit like moving
models) and an `Animator` (a ClipPlayer with a short crossfade). Rigs and libraries load once
through the scene's asset cache.

```
playClip(scene, e, "wave", {.loop = Loop::Once});
animatorSystem(scene, dt);                       // each update
if (clipEvent(scene, e, "hit")) ...              // fired during this update
if (clipFinished(scene, e)) playClip(scene, e, "idle");
```

An Animator also works without a RigVisual: the sandbox's held weapon samples its `grip` bone with
`animatorSample`.

## Sequences (`sequence.h`)

The engine side of cutscenes and other scripted moments. A sequence is a list of steps run one
after another. A step is a group of actions that start together, and it is over when all of them
are. An action is two functions: `update(dt)` returns true when it is done, and `finish()` jumps
straight to its end state, which is how skipping works.

## Cutscenes (`cutscene.h`)

Cutscenes are data, in a game's `assets/cutscenes/<name>.json`, so a scene can be written by hand
or by an LLM without code. While one plays, it owns the camera, the player stands still, black bars
frame the picture, and Space / E / Enter skips to the end. The verbs are `camera`, `spawn`, `move`,
`turn`, `anim`, `say`, `fade`, `title`, `letterbox`, `wait`, `flag` and `remove`. `spawn` goes through
the prefab registry or loads a rig model. Console: `cutscene <name>|stop`. The sandbox's intro is
`intro.json`.

## Where to start reading

`anim.h` (with an example at the top), `bbmodel.h`, `rigs.h`, `sequence.h`, then a cutscene JSON
and `cutscene.cpp`. Tests: `test_anim.cpp`, `test_bbmodel.cpp`, `test_bb_models.cpp` (every model's
texel density), `test_sequence.cpp`; scenarios `rig`, `cutscene`, `weapon_slots`.
