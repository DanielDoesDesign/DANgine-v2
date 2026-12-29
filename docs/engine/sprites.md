# Sprites: facing, depth offset, hit flash, direction sheets, blob shadows {#sprites}

Characters drawn as pixel sprites that turn with the camera, the way Squadfare draws them: a sheet
per action and direction, a white flash when hit, a dark blob on the ground under them. The engine
core draws the quads; the opt-in module `dangine_sprites8` picks the frame; `tools/sprites/` makes
the sheets.

## Core: `r.sprites().drawSprite` and `SpriteStyle` (`renderer.h`, `engine/src/render/sprite_batch.cpp`)

`r.sprites().drawSprite(texture, position, size, uvRect, tint, style)` (A3, `SpriteStage`) queues a quad; `SpriteStyle`
holds the per-sprite options:

- **facing**: `Upright` (the default, Doom style: stands up, turned about the vertical to face the
  camera), `Camera` (faces the camera fully and tilts back with its pitch, still standing on its
  bottom edge: Godot's `billboard`, which Squadfare's characters use) or `Ground` (lies flat across
  `style.up`, centred on the position: blob shadows).
- **lift**: metres from the position to the quad's bottom edge along the quad's own up. A
  camera-facing sprite with a negative lift turns about a point inside its cell (the feet), so the
  feet stay on the position whatever the camera's pitch.
- **depthOffset**: metres toward the camera in depth only. Each corner moves along its own line of
  sight (orthographic: against the view direction), so the sprite does not move on screen but wins
  the depth test against what stands that close behind it: a tilted sprite leaning into the floor or
  a wall, a second layer over the first.
- **flash**: 0..1, blends the colour to white (fog still applies). It is the world shader's
  `uFlash` uniform (location 2), set per batch range: sprites are grouped by texture and flash.
  `RenderStats::flashedSprites` counts the sprites drawn flashing.

## Core: components (`components.h`, `core_systems.h`)

- `SpriteVisual` gained `facing`, `depthOffset`, `uvRect` (a frame a system picked, used instead of
  the `frames`/`fps` strip when it has a width), and `overlay` / `overlayUv` (a second layer drawn
  over the first on the same quad, 1 cm nearer in depth). `lift` is now applied along the quad's up
  (the same as before for upright sprites).
- `Flash { time }`: drawn white while `time > 0`. `flash(scene, e, seconds = 0.15)` starts or
  restarts it; `flashSystem(scene, dt)` counts every Flash down (the game calls it each tick).
- `BlobShadow { radius, drop }`: `renderSystem` casts a ray straight down the collision world from
  just above the feet, up to `drop` metres; where it hits it draws a black disc lying on the surface
  (tilted to the hit normal), 3 cm toward the camera in depth. Nothing is drawn when the ray finds
  nothing. The disc is a 16 x 16 texture made once: solid in the middle and thinning out to the rim
  in an ordered (Bayer) dither, so it needs no blending and reads as pixel art. No shadow maps.

## Module `dangine_sprites8` (`engine/modules/sprites8/`)

A game links `DANgine::sprites8` and calls `registerSprites8(scene)` in its init.

**Directions** (`direction.h`). `Dir` is a direction on screen, clockwise from `Up` (the
character's back: it faces the way the camera looks) to `UpLeft`. `pickDir8(facingYaw, cameraYaw)`
gives the nearest of the eight from the entity's facing in the world and the camera's yaw (radians,
+ turns left, 0 north, like `Camera::yaw`). The camera rig's direction 0..7 (0 north, clockwise)
becomes a yaw with `cameraYawFromDir`. `pickDir(facing, camera, available, previous)` limits the
result to the directions a sheet has. The source sheets have six (no `Left` or `Right`): a side view
shows the diagonal next to it that was shown before, else the one the exact angle leans to, and dead
side-on the one facing the camera. That keeps turning through a side view from flickering.

**Sheets** (`sheet.h`). One atlas of equal cells, a row per action and direction, with a JSON:
`image`, `cell` [w, h], `pivot` [x, y] (the feet in cell pixels), `pixelsPerMetre`, and
`actions` → `fps`, `loop`, `clips` → direction → `{row, frames}`. `loadSheet(renderer, path)`
loads one (and keeps it for the program's life); `loadFirstSheet` takes the first of several that
loads (the real sheets, else the placeholder). `parseSheet` is the pure part (unit tested).

**The component and system** (`sprites8.h`). `Sprite8` holds the inputs (`sheet`, optional
`overlay` sheet for the torso layer, `action`, `facingYaw`) and what the system picked (`dir`,
`row`, `frame`, `clock`, `finished`). `sprites8System(scene, dt, cameraYaw)` restarts the clock when
the action changes, picks the direction and frame (`pickFrame`: looping actions wrap, one-shot ones
like death hold their last frame and set `finished`; an action the sheet lacks plays `idle`), and
writes the entity's `SpriteVisual`: texture, `uvRect`, size and lift from the sheet, and the overlay
layer's cell. It adds a camera-facing SpriteVisual when there is none; the game sets its facing and
depth offset. Drawing, lighting, the flash and the editor's marks are the core's.

**Watches and commands.** `sp8_count`, and about the player entity's Sprite8: `sp8_dir` (0 up ..
7 up_left), `sp8_row`, `sp8_frame`, `sp8_finished`. `sp8_action <name> [entity]`,
`sp8_face <degrees> [entity]`. In the core: `flash [entity|player] [seconds]`, watches
`flash_player` and `r_flashed_sprites`.

## Tools (`tools/sprites/`, Python stdlib only)

- `pack_sprites.py` turns per-action, per-direction strips (`walk_down.png`, `walk_left_up.png`, any
  case, either side first) into an atlas plus the JSON, dropping empty trailing cells and finding the
  feet from the first action's down-facing cells. Without arguments it packs the Male adventurer
  from the reference project (the free pack's idle, walk and death; run from the Premium pack when
  it is there) into `game/squadfare/assets_dev/sprites/`, which is git-ignored (the packs are dev
  only). The Squadfare build copies `assets_dev/` next to the executable.
- `make_placeholder.py` draws a stand-in with the same layout (48 x 64 cells, 8 frames; idle, walk
  and death in six directions, run in eight: a figure coloured by action, the face on the sides that
  face the camera, a nose pixel pointing the way it faces) and packs it into the committed
  `game/squadfare/assets/sprites/test/placeholder.{png,json}`. The idle and walk rows sit where the
  real sheet's do, so scenarios pass with either.
- `png.py`: reading and writing PNGs with zlib (Pillow is not assumed).

The source sheets are 48 x 64 cells with 8 frames a strip (not 64 x 64 with 6), at 64 pixels a
metre, the feet about 44 pixels down the cell.

## In Squadfare

`playerSprite` in `squadfare.cpp` gives the player entity a `Sprite8` (the packed Male adventurer,
else the placeholder), a camera-facing SpriteVisual with a 0.3 m depth offset, and a 0.12 m
BlobShadow. Facing follows horizontal movement, as the source's SpriteManager; the action is walk or
idle by speed. The camera yaw is the player camera's until the camera rig (step 7) hands over its
direction. Scenarios: `sprites_turn` (turning the camera changes the row; the 6-direction fallback;
facing the way it walks) and `sprites_flash` (a hit flashes for its time).
