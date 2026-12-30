# World environment {#environment}

A level's world light, fog and sky backdrop: the baseline every game gets, kept in the level JSON as
one `"environment"` object (`dangine/environment.h`, `engine/src/scene/environment.cpp`).

```json
"environment": {
  "ambient": [0.6, 0.6, 0.6],
  "sun": {"direction": [0.37, 0.84, 0.4], "color": [0.55, 0.55, 0.55]},
  "fog": {"on": true, "color": [0.61, 0.76, 0.85], "start": 40, "end": 120},
  "sky": {"on": true, "top": [0.35, 0.5, 0.75], "horizon": [0.66, 0.67, 0.69], "bottom": [0.35, 0.38, 0.4]}
}
```

- **Light.** The renderer lights meshes made `lit` (`MeshData::lit`) in the world shader:
  colour x (ambient + sun colour x max(0, n . to sun)), `Renderer::setWorldLight`. Kinds that bake
  their light into vertex colours (the sandbox's grid, terrain, scene levels) keep it. The tile kind
  makes its meshes lit and sets `LevelView::environmentLit`, so the entities follow the environment
  too: models draw their plain-colour copies (`ModelAsset::litMeshes`) and `Draw3D` shapes their white
  copies (`Draw3D::litMesh`) through `r.world().drawMeshLit` (lit by the sun on their normals, plus
  the scene's lights), and `lightingSystem` does not bake them. Every such level has a sun, whether
  or not the day and night cycle runs (it is off unless the level turns it on, as `lights_test` does).
- **Fog** with `inOrtho` (`FogSettings`): under an orthographic camera it is measured along the view
  axis, so an iso view fogs its far side; the editor's top, front and side views stay clear.
- **Sky backdrop** (`SkySettings::backdrop`): a banded screen gradient, top through horizon to bottom,
  which an orthographic view can show (the procedural sky needs view rays).
- **Defaults.** A level without the object, or a key of it, gets the game's
  (`LevelFiles::environment`, `levels.h`); Squadfare's keeps the light its tiles were baked with,
  and the source's fog and sky colours.
- **Editing.** The studio's **Lighting** panel (View > Lighting; it starts floating, dock it anywhere) edits the open
  level's environment live; Save writes it, Game default drops it. `ed_env` prints it over MCP.

## Day and night

`"cycle": {"on": true, "hour": 17.5, "dayLength": 120, "nightAmbient": [0.05, 0.06, 0.12]}` in the
environment turns the day on. The level's light, fog and sky are noon's; `environmentAt(env, hour)`
derives any other hour from them:
- the sun rises in the east at 6:00, sets in the west at 18:00, and warms toward dusk;
- a faint blue moon lights the night;
- ambient fades to `nightAmbient`, and the sky and fog darken with it.

`runDayNight` (called by `drawLevel`) moves `World::hour` with the game clock: one day every
`dayLength` seconds, frozen while paused. `World::daylight` (0 at night, 1 in the day) is what
night-only lights read. The Lighting panel's **Day and night** section edits the cycle;
`env_hour [h]` reads or sets the hour, and the watches `env_hour`, `env_daylight` follow it.

## Lights

Point and spot lights are entities with a `LightSource` (`components.h`): colour, radius,
intensity, and for spots the cone, softness and pitch (aimed along the entity's yaw). `Night only`
lights scale by 1 - daylight, like street lamps. Each frame `drawLevel` hands the 32 nearest to the
camera's focus to the renderer (`Renderer::setSceneLights`, `SceneLight`); the world shader adds them
to lit meshes with a banded falloff that suits the pixel look. Watch `env_lights` counts them.

A game opts in with `addLightPrefabs(scene)` (`dangine/light_prefabs.h`): the `point_light` and
`spot_light` prefabs in the **Lights** group, with params `color`, `radius`, `intensity`, `pitch`,
`cone`, `softness`, `night`. A light is an entity like any other: it shines from its own `pos` (x, y, z).
An older level file (format 1, see @ref levels) stood it on the floor and raised it by a `height` param;
the editor folds that into its y when it upgrades the file (`PrefabRegistry::liftParam`). They show in
the scene tree, are edited in Properties, and editing views draw a mark for each (a cross, the radius
or the spot's aim). Squadfare's test level `lights_test` shows them all, through a fast day.

Sprites are not lit by point and spot lights yet; the environment's sun and ambient tint them.

A game can add more on top (its own keys in the level, read by its hooks).

## Water

A body of water is an entity: the `water` prefab (`dangine/water_prefabs.h`, a game opts in with
`addWaterPrefabs(scene)`), in the **Environment** group. Its `pos` is the surface's centre; params
`size` (x z metres), `depth` (down from the surface), `colour` and `opacity`. It is drawn as a
see-through tinted volume (a `Draw3D` alpha blended at its `opacity`: `WorldStage::drawMeshBlended`) and
carries a `WaterVolume` (size, depth) for gameplay that asks where water is. The editor picks it by a
small handle at its centre, so the surface never takes clicks meant for what lies in it. Squadfare's
Riverlands has the source's river (100 x 200, just under the ground, its additive blue as a tint) and
BasicLevel the source's blue floor plane.
