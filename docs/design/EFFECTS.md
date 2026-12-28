# Effects: projectile looks and particle effects

Branch `effects` (off `main`, 2026-12-28). The disc and the grenade look as in the source (a flat
cylinder, a sphere) and stream their effects; particle effects become data, edited in a studio tab.

## Decisions (the user, 2026-12-28)

- Our own particle system (the engine's `dangine_particles`, extended), not Effekseer: it keeps the
  texel look (cut-out, dithered fades, no blending).
- The studio's **Effects** tab is a big edit: studio-only, no Quick Edit side (as Tables).
- Projectile looks are the game's: `assets/data/projectile_visuals.csv` (mesh, size, colour, shadow,
  effect); the combat module stays without visuals.
- Curves (size and colour over a particle's life) are edited with **ImPlot** (vcpkg).

## From the source

| | Disc (`Disc.tscn`) | Grenade (`Grenade.tscn`) |
|---|---|---|
| Mesh | cylinder r 0.2, h 0.03, (0.06, 0.2, 1.0) | sphere r 0.05, (0.73, 0.48, 0.25) |
| Shadow | black cylinder r 0.3 on the ground under it (DownCast) | none |
| Effect | 49 particles, life 0.44 (random 0.61), from its surface points, up to 5 m/s, no gravity, tube trails r 0.05 (0.25, 1, 1, 0.54) lasting 0.79 s | 13 particles, life 0.2, 2..9.58 m/s, inherit 0.855 of its velocity, orbit 0.77..2, yellow 0.01 m squares |

## Steps

1. **Projectile looks (game).** `projectile_visuals.csv`; the disc a flat cylinder with its ground
   shadow, the grenade a sphere (engine primitives, `Draw3D`). Status: done.
2. **Effects (engine, `dangine_particles`).** An effect is emitters: a rate and / or a burst, a shape
   (point, sphere, disc), direction and spread, speed, inherited velocity, orbit, life, gravity, drag,
   size and colour over life (curves), trails (a dotted ribbon of past positions). Effects are JSON in
   `assets/effects/`, read from the source tree like the data tables; started at a point or attached
   to an entity (it follows it, turns with its yaw, and stops when the entity goes). Docs:
   `docs/engine/particles.md`. Status: done (engine tests; the watches `pt_effects`, `pt_trail_dots`).
3. **The disc's and the grenade's effects (game).** `disc_trail.json`, `grenade_sparks.json` from the
   numbers above, named in `projectile_visuals.csv`. Status: done. Read across from the source:
   Godot's `amount / lifetime` is the rate (disc 111.4, grenade 65 a second); the disc's spray is
   along its heading (the particle node's -Y, turned onto the disc's forward); the grenade's material
   sets no gravity, so Godot's default 9.8 applies; the disc's trail colour is opaque (its material
   has no transparency, so the 0.54 alpha did nothing). The grenade's 0.01 m squares are smaller than
   a texel at most zooms: as in the source, to tune in the tab.
4. **ImPlot and the studio's Effects tab (editor).** The effect list, its emitters' fields, curves on
   ImPlot, a preview (the effect on a dummy standing, circling or flying), save. Status: done:
   `dangine_particles_editor` (`effects_editor.h`, linked by Squadfare's editor layer), the tab through
   `studio_workspace.h`; `ed_tab effects`, `ed_effect <name> [motion] [view]`, `ed_effects`. Checked
   over MCP: the panels, the preview's counts (the disc flying: about 30 particles and 210 trail dots),
   an emitter duplicated live, Reload, Save to both folders.
