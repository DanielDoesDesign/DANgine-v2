# Components

Every component struct in `dangine/components.h` (30) and in the headers under `game/squadfare/` (37),
with its fields, who reads and writes it, and whether it is authored or run-time.
Made by hand from the source on 2027-01-01; it does not update itself.

## How to read it

**There are no JSON prefab files.** A prefab is a C++ recipe (`PrefabRegistry::spawn`, or the agent factory)
that adds the components. Data then fills them, each layer over the one before:

1. the C++ default and the recipe's constants;
2. data: `assets/data/*.csv` and `assets/agents/*.json` (and `assets/projectiles/*.json` for looks);
3. the level entry (`assets/maps/*.SFlevel`): its params, read by the `levelHooks.entityParams` hooks, then its
   optional `"components"` block, which sets reflected fields on components the recipe already added;
4. tweaks (`editor/tweaks.json`, debug builds only).

No Squadfare map uses a `"components"` block today.

**Category**

- **[Blueprint / JSON]**: a spawn recipe gives it to the entity, and it holds at least one design value (or is a
  marker chosen by data). Many also carry run-time state.
- **[Runtime / Tag]**: systems add, remove or fill it while the game runs, or it is an empty internal marker.

**Columns**

- **Fields**: `†` marks run-time state (timers, handles, caches), which nobody authors.
- **Read by / Written by**: the systems and functions that touch it. "Adds" is who puts it on an entity.
- `quoted` brain and movement names are registered callbacks (`registerBrain`, `registerMovementRules`).
- **R** after a name: reflected, so the inspector, `ent_set`, tweaks and a level's `"components"` block can also
  write its reflected fields. **RL**: reflected as live state, which tools show read only. These generic writers
  are not repeated in each row. Generic tool readers (the scene tree's labels, `entityBounds`) are mostly left out.

## Engine: `dangine/components.h`

All in [components.h](../engine/include/dangine/components.h), namespace `dangine`.

### Authored

| Component | File | Fields | Read by | Written by | Category |
|---|---|---|---|---|---|
| `Name` | [components.h:22](../engine/include/dangine/components.h#L22) | `string kind` | `applyTweaks` (the kind), `ctfStart`, `standOf`, flag and foliage entry hooks, `resolveSpeaker`, `findSpeaker`, editor, scene tree, logs | Adds: every prefab recipe, the agent factory, `createLevelEntity`. Not changed after | [Blueprint / JSON] |
| `Transform` **R** | [components.h:32](../engine/include/dangine/components.h#L32) | `vec3 position`, `float yawDeg`, `vec3 scale`, `float pitchDeg`, `float rollDeg` | Almost every system: `renderSystem`, `lightingSystem`, `poseSnapshotSystem`, `sleepSystem`, `areaTrackSystem`, combat, AI, aim, UI overlays | Adds: every recipe. Engine: `agentSystem`, `playerSyncSystem`, `bodySystem`, `applyPose`, `scaleEntity`, `linkLevelParents`, `sculptTerrain`, cameras, cutscenes, the editor. Modules: `projectileSystem`, `lootSystem`, `probedBodySystem`, `placeOccupant`, `vehicleSystem`, `dismount`. Game: `squadfare_mob` movement, `cameraRigFollow`, `turretSystem` (the pivot), `ctfSystem`, `poseHeldGun`, `protoMeshSystem`, `showcaseMobSystem`, `gunPickupSystem` (scale), the projectile launcher (roll) | [Blueprint / JSON] |
| `UiPanel` **R** | [components.h:54](../engine/include/dangine/components.h#L54) | `string name` | `makeNode` (scene tree), the scene watches | Adds: `applyPanelParam` (the entry's `panel`) | [Blueprint / JSON] |
| `SpriteVisual` **R** | [components.h:67](../engine/include/dangine/components.h#L67) | `TextureHandle texture`, `vec2 size`, `int frames`, `float fps`, `float lift`, `float bob`, `float phase`, `float minLight`, `bool fullbright`, `SpriteFacing facing`, `float depthOffset`, `vec4 uvRect`†, `TextureHandle overlay`†, `vec4 overlayUv`†, `bool smooth`† | `renderSystem`, `lightingSystem`, `drawBlobShadowsImpl`, `lightSpawned`, `onAreaLoaded`, `torsoDrawSystem`, dialogue (height) | Adds: the `sprite` (foliage) prefab, `loadSingleSprite`, `loadLayeredSprites`, `partChild`, `Projectiles::dress`, `DroppedItems::dress`, `TrainingTargets::spawn`. Changes: `sprites8System` (the frame), `torsoDrawSystem`, `agentVisualSystem` (`smooth`, and removes it), the foliage entry hook | [Blueprint / JSON] |
| `BlobShadow` **R** | [components.h:94](../engine/include/dangine/components.h#L94) | `float radius`, `float drop` | `drawBlobShadowsImpl` | Adds: `loadSingleSprite`, `loadLayeredSprites`, `protoMeshSystem`, `TrainingTargets::spawn`, `DroppedItems::dress`, `Projectiles::dress` (radius from `assets/projectiles/*.json`). Not changed after | [Blueprint / JSON] |
| `PickBox` | [components.h:102](../engine/include/dangine/components.h#L102) | `vec3 min`, `vec3 max` | `entityBounds` (editor picking, `probeRay`), `drawAiBadge`, the component shapes | Adds: `makeAgent` (from the body), `spawnMob`, the `water` prefab. Not changed after | [Blueprint / JSON] |
| `Draw3D` **R** | [components.h:110](../engine/include/dangine/components.h#L110) | `MeshHandle mesh`†, `MeshHandle litMesh`†, `vec3 colour`, `vec3 boundsMin`, `vec3 boundsMax`, `float coverage`, `float opacity` | `renderSystem`, `entityBounds` | Adds: the primitive and `water` prefabs (entry `size`, `colour`, `opacity`), `addBuildingParts`, `Projectiles::dress`. Changes: `tintBuildingParts`, `shadeBuildingParts` | [Blueprint / JSON] |
| `ModelVisual` **R** | [components.h:130](../engine/include/dangine/components.h#L130) | `const ModelAsset* model`, `vector<MeshHandle> baked`†, `float lift`, `float bob`, `float spin`, `vec3 tint`, `bool smooth`†, `ModelStandIn standIn`† | `renderSystem`, `gunPickupSystem`, `probeFootprint`, `entityBounds`, unload paths (`despawn`, `clearLevel`) | Adds: its prefab file (`assets/prefabs/buildings`), `spawnProp` (`props.csv`), the `bike` and `flag` prefabs, gun pickups' `show` (the gun's model), `protoMeshSystem`, `poseHeldGun`. Changes: `lightingSystem` (`baked`), `buildingVisualSystem` (`model`, `baked`), `vehicleSystem` (`smooth`), `setStandIn` | [Blueprint / JSON] |
| `LightSource` **R** | [components.h:155](../engine/include/dangine/components.h#L155) | `vec3 color`, `float radius`, `float height`, `LightKind kind`, `float intensity`, `float pitchDeg`, `float coneDeg`, `float softness`, `bool nightOnly` | `lightingSystem`, `drawLevel`, `renderSystem` (the haze), `drawLightMarks`, `entityBounds` | Adds: the `point_light` and `spot_light` prefabs. Changes: their entry hook (`color`, `radius`, `intensity`, `height`, `pitch`, `cone`, `softness`, `night`), `scaleEntity` (`height`) | [Blueprint / JSON] |
| `Solid` | [components.h:168](../engine/include/dangine/components.h#L168) | `AABB box` | `loadOutdoors` (the walk grid), `adoptChunkEntities`, `probeFootprint`, `onAreaUnloaded`, `entityBounds` | Adds: **sandbox only**. Changes: `scaleEntity`, `sculptTerrain` | [Blueprint / JSON] |
| `Tint` **R** | [components.h:173](../engine/include/dangine/components.h#L173) | `vec3 color` | `renderSystem` | Adds: `spawnMob`, `finishBuilding`, `spawnProp`, the `flag` prefab, `TrainingTargets::spawn`, `protoMeshSystem`. Changes: `assignTeam`, `shadeWreck`, `setFlagTeam`, `showcaseMobSystem` | [Blueprint / JSON] |
| `Interactable` **R** | [components.h:178](../engine/include/dangine/components.h#L178) | `string prompt`, `string action`, `float radius`, `float aim` | `talkConversation` | Adds: **sandbox only** (Squadfare has its own `Interactable`, below) | [Blueprint / JSON] |
| `AudioListener` | [components.h:191](../engine/include/dangine/components.h#L191) | `bool cameraFacing` | `audioListenerSystem` | Adds: `spawnPlayerAgent` (a child at the player's head). Not changed after | [Blueprint / JSON] |
| `Body` | [components.h:197](../engine/include/dangine/components.h#L197) | `PlayerController controller`†, `PlayerMoveSettings settings`, `PlayerInput input`† | `bodySystem`, `chunkEdgeSystem`, `poseSnapshotSystem`, `lightingSystem` and `linkLevelParents` (skip it), `isSleeper` | Adds: **sandbox only**. Changes: `bodySystem`, `chunkEdgeSystem`, `sculptTerrain`, Squadfare's knockback hook (`registerHurtboxKnockback`) | [Blueprint / JSON] |
| `Portal` **R** | [components.h:204](../engine/include/dangine/components.h#L204) | `string level`, `string spawn`, `AABB trigger`, `string message`, `optional<vec3> approach` | `portalSystem`, `startEnter`, `updateEnter`, `loadOutdoors` | Adds: **sandbox only**. Not changed after | [Blueprint / JSON] |
| `Sealed` **R** | [components.h:213](../engine/include/dangine/components.h#L213) | `string flag`, `string message`, `float cooldown`† | `portalSystem`, `updateEnter` | Adds: **sandbox only**. Changes: `portalSystem` (`cooldown`) | [Blueprint / JSON] |
| `Squash` **R** | [components.h:220](../engine/include/dangine/components.h#L220) | `float amount` | `bodySystem` | Adds: **sandbox only**. Not changed after | [Blueprint / JSON] |
| `Npc` **R** | [components.h:225](../engine/include/dangine/components.h#L225) | `string id`, `string name` | `talkConversation`, `resolveSpeaker`, `displayName`, `say`, `findSpeaker`, `startVisit`, `questStep`, `talkTo` | Adds: **sandbox only**. Not changed after | [Blueprint / JSON] |
| `PlayerStart` | [components.h:236](../engine/include/dangine/components.h#L236) | none (marker) | `applyPlayerStart`, `loadTiles` | Adds: `createLevelEntity` (a `player_start` entry) | [Blueprint / JSON] |
| `RigVisual` **R** | [components.h:245](../engine/include/dangine/components.h#L245) | `const RigAsset* rig`, `vec3 tint` | `renderSystem`, `findClip`, `nearestRig` | Adds, changes: `setRig` (from cutscenes, the console's rig command, an entry's `model`). No Squadfare prefab has one | [Blueprint / JSON] |

### Run-time

| Component | File | Fields | Read by | Written by | Category |
|---|---|---|---|---|---|
| `LevelRef` | [components.h:27](../engine/include/dangine/components.h#L27) | `int index`† | The editor (selection, unsaved marks), `levelIndexOf` (tweaks), `linkLevelParents`, `liveEntries`, `onAreaUnloaded`, `adoptChunkEntities`, `sculptTerrain` | Adds: `spawnOutdoorEntity`, `spawnMapEntity`. Changes: `Editor::removeLive` | [Runtime / Tag] |
| `ToolOnly` | [components.h:42](../engine/include/dangine/components.h#L42) | none (tag) | `cameraSystem`, `drawSceneHelpers`, `pickBox`, the scene tree, the MCP scene tools | Adds: `EditorView::placeRig`, `EditorView::ensure` | [Runtime / Tag] |
| `Hidden` | [components.h:46](../engine/include/dangine/components.h#L46) | none (tag) | `renderSystem`, `drawHealthBars`, the scene tree | Adds and removes: `respawnSystem` / `respawnMe`, `vehicles::mount` / `dismount`, `syncParts` (Mockup) | [Runtime / Tag] |
| `ViewHidden` | [components.h:50](../engine/include/dangine/components.h#L50) | none (tag) | `renderSystem`, the scene tree | Adds and removes: `setViewHidden` (the editor's eye, the console) | [Runtime / Tag] |
| `PrevPose` | [components.h:61](../engine/include/dangine/components.h#L61) | `vec3 position`†, `float yawDeg`† | `shownTransform` (the drawn blend), `movingNow` | Adds: the agent factory, `spawnCameraRig`, `spawnCamera`, `Projectiles::dress`, `poseSnapshotSystem` (bodies). Changes: `poseSnapshotSystem`, `snapPose`, `placeOccupant`, `probedBodySystem` | [Runtime / Tag] |
| `Flash` | [components.h:88](../engine/include/dangine/components.h#L88) | `float time`† | `renderSystem`, `torsoDrawSystem` | Adds, changes: `flash` (the hit flash), `flashSystem` (counts down), `torsoDrawSystem` (copies it to the torso) | [Runtime / Tag] |
| `LitTint` | [components.h:146](../engine/include/dangine/components.h#L146) | `vec3 light`† | `renderSystem` | Adds: `lightingSystem`, `lightSpawned`, `onAreaLoaded`. Changes, removes: `Bench::applyLight` | [Runtime / Tag] |
| `Asleep` | [components.h:232](../engine/include/dangine/components.h#L232) | none (tag) | `agentSystem`, `bodySystem`, `animatorSystem`, `areaTrackSystem`, `probedBodySystem`, `meleeAttackSystem`, `sleepCounts` | Adds and removes: `sleepSystem`. Adds: `chunkEdgeSystem` | [Runtime / Tag] |
| `InArea` | [components.h:240](../engine/include/dangine/components.h#L240) | `int area`† | `renderSystem` (area culling), `sleepSystem` | Adds, changes: `areaTrackSystem` | [Runtime / Tag] |
| `Animator` | [components.h:252](../engine/include/dangine/components.h#L252) | `ClipPlayer player`†, `string clip`†, `const ClipLibrary* library`†, `shared_ptr<const Clip> owned`†, `vector<ClipEvent> events`†, `vector<pair<string, BoneTRS>> fadeFrom`†, `float fade`†, `float fadeTime`† | `renderSystem`, `clipFinished`, `clipEvent`, `findClip`, `isSleeper` | Adds: `setRig`, `playClip`. Changes: `playClip`, `stopClip`, `animatorSystem` | [Runtime / Tag] |

`ModelStandIn` ([components.h:122](../engine/include/dangine/components.h#L122)) is not a component: it is a value
inside `ModelVisual` (`texture`, `uv`, `size`, `lift`, `cameraPitchDeg`), filled by `vehicles::setStandIn`.

## Squadfare: headers under `game/squadfare/src/`

Namespace `squadfare`.

### Authored

| Component | File | Fields | Read by | Written by | Category |
|---|---|---|---|---|---|
| `Building` | [building.h:42](../game/squadfare/src/buildings/building.h#L42) | `vec3 size`, `int cost`, `int menuOrder`, `bool requiresFlat`, `int footprint`, `string needsNear`, `float nearRange`, `int power`, `string kind`†, `int colliderTag`† | `turretSystem`, `spawnerSystem`, `teamPower`, `powered`, `teamAssets`, `TileNavigation`, `Placement::cellFree`, `BuildingMenus`, `Carry`, `knowBot`, `melee_enemy` brain, `meleeAttackSystem`, the repair gun, actions, `insideBuilding` | Adds: its prefab file (`assets/prefabs/buildings`). Changes: the death hook in `registerBuildings` (`colliderTag`) | [Blueprint / JSON] |
| `BuildingVisual` | [building_visual.h:22](../game/squadfare/src/buildings/building_visual.h#L22) | `array<string, 4> models`, `int shown`†, `float preloadIn`†, `int preloaded`† | `buildingVisualSystem`, `buildingPreloadSystem`, `assignTeam` | Adds: its prefab file (`assets/prefabs/buildings`). Changes: `buildingVisualSystem` (`shown`), `buildingPreloadSystem` (`preloadIn`, `preloaded`) | [Blueprint / JSON] |
| `Carryable` | [carry.h:25](../game/squadfare/src/interaction/carry.h#L25) | `bool canCarry`, `bool toInventory`, `bool canStore`, `bool canReposition` | `Carry::update`, `Carry::pickUp`, `hoveredAt` | Adds: `finishBuilding` (`gem_deposit`). Not changed after | [Blueprint / JSON] |
| `GunPickup` | [gun_pickup.h:17](../game/squadfare/src/gameplay_elements/gun_pickup.h#L17) | `string gun` | `gunPickupSystem` | Adds: the `gun_pickup` prefab. Changes: its entry hook (`gun`) | [Blueprint / JSON] |
| `HealthBar` | [health_bars.h:25](../game/squadfare/src/ui/overlays/health_bars.h#L25) | `HealthBarStyle style`, `float lift` | `drawHealthBars` | Adds: its prefab file (`assets/prefabs/buildings`), `spawnMob`. Not changed after | [Blueprint / JSON] |
| `Income` | [income.h:10](../game/squadfare/src/buildings/income.h#L10) | `int amount`, `float every`, `float timer`† | `incomeSystem` | Adds: its prefab file (`assets/prefabs/buildings`). Changes: `incomeSystem` (`timer`) | [Blueprint / JSON] |
| `Interactable` | [interaction.h:25](../game/squadfare/src/interaction/interaction.h#L25) | `string prompt`, `float radius`, `float height`, `float centre`, `float promptLift`, `string action` | `Interaction::update`, `Interaction::use`, `Interaction::drawPrompt` | Adds: `finishBuilding` (`inventory_station`), the `bike` prefab. Not changed after | [Blueprint / JSON] |
| `Jetpack` **R** | [jetpack.h:14](../game/squadfare/src/agents/movement/jetpack.h#L14) | `float force`, `float terminalUp`, `float fuel`†, `float fuelMax`, `float drain`, `float regen`, `bool jetting`† | `jetTick`, `jetPlumeSystem`, `agentVisualSystem`, the HUD, `kindOf` (Agents tab) | Adds: `addAgentKit` (C++ defaults). Changes: `jetTick` by `squadfare` movement (`fuel`, `jetting`), `StationScreen::purchase` (`drain`, from `armor.csv`) | [Blueprint / JSON] |
| `LootDrop` | [death_drop.h:8](../game/squadfare/src/common/death_drop.h#L8) | `string table` | The death hook in `registerDeathDrop` | Adds, changes, removes: `applyMobArchetype` (the agent file's `loot`). Adds: `TrainingTargets::spawn` | [Blueprint / JSON] |
| `MeleeAttack` **R** | [melee_attack.h:20](../game/squadfare/src/agents/weapon/melee_attack.h#L20) | `float damage`, `float cooldown`, `float reach`, `float knockback`, `float knockbackUp`, `float blend`, `bool agentsOnly`, `float ready`†, `float swing`†, `vector<EntityId> hit`†, `int swings`† | `meleeAttackSystem`, `meleeDebugDraw`, the `sf_mob_swings` watch | Adds: `addAgentKit` (`playerMelee`), `spawnMob`. Changes: `applyMobArchetype` (the mob's agent file), `meleeAttackSystem` (state). Removes: `showcaseMobSystem` | [Blueprint / JSON] |
| `MeleeEnemyTuning` **R** | [melee_enemy_brain.h:21](../game/squadfare/src/agents/brain/melee_enemy_brain.h#L21) | `float aggroRadius`, `float attackRange`, `float forwardWeight`, `float strafeWeight`, `float preferredRange`, `float strafeFlipInterval`, `bool rushTarget`, `float separationStrength`, `float separationRadius`, `bool strafeRight`†, `float strafeTimer`†, `uint32 rng`† | `melee_enemy` brain, `pickTarget`, `perceive`, the `sf_spawn` commands and watches (as the mark of a mob) | Adds: `spawnMob`. Changes: `applyMobArchetype` (the mob's agent file), `melee_enemy` brain (state) | [Blueprint / JSON] |
| `Mover` **RL** | [mover.h:20](../game/squadfare/src/agents/movement/mover.h#L20) | `MoveRules rules`, `MoveState state`†, `vec2 facing`†, `vec2 burst`†, `float burstLeft`†, `float cooldown`†, `bool lungeQueued`† | `squadfare` and `squadfare_mob` movement, `agentVisualSystem`, `meleeAttackSystem`, the AI debug badge, the movement watches | Adds: `addAgentKit`, `spawnMob` (`agent.json` `movement`). Changes: both movement rules (state), `meleeAttackSystem` (`lungeQueued`), `applyMobArchetype` and `applyPlayerMoveRules` (`rules`), `Carry::setPenalty` (`rules.speedBonus`), `sf_mass` | [Blueprint / JSON] |
| `Respawn` | [respawn.h:17](../game/squadfare/src/agents/respawn/respawn.h#L17) | `float respawnTime`, `float timer`†, `bool timerActive`† | `respawnSystem`, the death hooks in `registerRespawn` and `registerDeath` | Adds: `addRespawn` (C++ defaults). Changes: the death hook in `registerRespawn`, `respawnSystem` | [Blueprint / JSON] |
| `ShowcaseMob` | [showcase_mob.h:21](../game/squadfare/src/gameplay_elements/showcase_mob.h#L21) | `string archetype`, `int team`, `EntityId mob`† | `showcaseMobSystem` | Adds: the `showcase_mob` prefab. Changes: its entry hook (`archetype`, `team`), `showcaseMobSystem` (`mob`) | [Blueprint / JSON] |
| `SpawnPoint` | [spawn_points.h:15](../game/squadfare/src/game_types/spawn_points.h#L15) | `vector<string> groups` | `findSpawn`, the scene tree's team sections | Adds: the `spawn_point` prefab, and the entry hook on any entity with `groups`. Changes: that hook | [Blueprint / JSON] |
| `Spawner` **R** | [spawner.h:25](../game/squadfare/src/buildings/spawner/spawner.h#L25) | `SpawnMode mode`, `float period`, `int difficulty`, `string archetype`, `string field`, `float interval`, `bool onStart`, `bool enabled`, `float timer`†, `float drain`†, `bool started`†, `vector<string> queue`†, `uint32 rng`† | `spawnerSystem`, `spawnerOverlay` (the editor), the spawner watches | Adds: `finishBuilding`. Changes: the entry hook (`props`), `spawnerSystem` (state), `queueWave` and `spawnNow` (`sf_wave`, the editor's button) | [Blueprint / JSON] |
| `Stamina` **R** | [stamina.h:9](../game/squadfare/src/agents/stats/stamina.h#L9) | `float current`†, `float max`, `float regen`, `float regenDelay`, `float runDrain`, `float dodgeCost`, `float meleeCost`, `float delay`† | `squadfare` movement, `staminaSystem`, the HUD, the movement watches | Adds: `addAgentKit` (`agent.json` `movement`). Changes: `squadfare` movement (drains), `staminaSystem` (refills), `applyPlayerMoveRules`, `sf_stamina` | [Blueprint / JSON] |
| `TurretGun` **R** | [turret.h:11](../game/squadfare/src/buildings/turret.h#L11) | `float range`, `float period`, `float ready`†, `EntityId target`†, `int shots`†, `float muzzleHeight`, `float muzzleReach` | `turretSystem` | Adds: `finishBuilding` (`small_turret`). Changes: `turretSystem` (state) | [Blueprint / JSON] |
| `Upgradable` | [upgradable.h:10](../game/squadfare/src/buildings/upgradable.h#L10) | `int level`†, `int maxLevel` | `canUpgrade`, `BuildingMenus::buttonText` | Adds: `finishBuilding` (`small_turret`). Changes: `upgrade` (`level`) | [Blueprint / JSON] |
| `VisualConfig` | [visual_config.h:38](../game/squadfare/src/agents/visual/visual_config.h#L38) | `string system`, `string visualType`, `string visualId`, `string protoMesh`, `string legsSheet`, `string torsoSheet`, `string headMesh`, `string worn`† | `agentVisualSystem`, the Agents tab's slots | Adds, changes: `setVisualConfig` (the agent file's `visual`). Changes: `agentVisualSystem` (`worn`), the `player_start` entry hook (`visual`), `sf_visual_set` | [Blueprint / JSON] |
| `Wreckable` | [death.h:19](../game/squadfare/src/common/death.h#L19) | none (marker) | The death hooks in `registerDeath` and `registerBuildings`, `insideBuilding`, `repairable`, `teamAssets`, `drawHealthBars` | Adds: its prefab file (`assets/prefabs/buildings`) | [Blueprint / JSON] |

### Run-time

| Component | File | Fields | Read by | Written by | Category |
|---|---|---|---|---|---|
| `AgentLife` | [respawn.h:23](../game/squadfare/src/agents/respawn/respawn.h#L23) | `bool dead`†, `float deadTime`†, `int livesLeft`†, `bool respawnAvailable`† | `isDead`, `respawnSystem`, `manualRespawn`, `Observer::update`, `ctfSystem`, `touchers` | Adds: `addRespawn`. Changes: the death hook in `registerRespawn`, `respawnSystem`, `manualRespawn` | [Runtime / Tag] |
| `AimController` **RL** | [aim_controller.h:37](../game/squadfare/src/agents/weapon/aim_controller.h#L37) | `float radius`†, `bool valid`†, `vec3 body`†, `vec3 target`†, `float angle`†, `float distance`† | `drawAimGizmo`, `AutoZoom::update`, `LevelState::update`, the aim watches | Adds: `addAgentKit`. Changes: `aimSystem` | [Runtime / Tag] |
| `BotClaim` | [bot_knowledge.h:26](../game/squadfare/src/agents/brain/bot_knowledge.h#L26) | `string job`†, `EntityId target`† | `knowBot`, `sf_bot` | Adds, changes: `ai` brain | [Runtime / Tag] |
| `BuildingPivot` | [building_parts.h:29](../game/squadfare/src/buildings/building_parts.h#L29) | none (tag) | `buildingPivot` (for `turretSystem`), `shadeBuildingParts`, `tintBuildingParts` | Adds: `addBuildingParts` | [Runtime / Tag] |
| `CameraRig` | [camera_rig.h:28](../game/squadfare/src/camera/camera_rig.h#L28) | `int targetDir`†, `float turnSeconds`, `float pitchSpeed`, `float followRate`, `EntityId camera`†, `float fromYaw`†, `float toYaw`†, `float turnT`†, `bool turning`† | `cameraRigKeys`, `cameraRigFollow`, `rigCamera`, `rigHeading` | Adds: `spawnCameraRig` (each level load). Changes: `cameraRigFollow` (the turn; `followRate` from `sf_cam_follow`), `turnRig` | [Runtime / Tag] |
| `CtfFlag` | [ctf.h:16](../game/squadfare/src/game_types/ctf.h#L16) | `int team`†, `EntityId stand`†, `EntityId carrier`†, `float droppedFor`† | `ctfSystem`, `carrying` | Adds: `ctfStart`. Changes: `ctfStart`, `ctfSystem` | [Runtime / Tag] |
| `Dying` | [death.h:12](../game/squadfare/src/common/death.h#L12) | `float time`†, `float finished`† | `dyingSystem` | Adds: the death hook in `registerDeath`. Changes: `dyingSystem` | [Runtime / Tag] |
| `Frozen` | [ai_brain.h:42](../game/squadfare/src/agents/brain/ai_brain.h#L42) | none (tag) | `ai` brain, `melee_enemy` brain, the `squadfare_player` controller | Adds and removes: `TeamGame::setFrozen`. Adds: the death hooks in `registerDeath` and `registerRespawn`. Removes: `respawnMe` | [Runtime / Tag] |
| `GunController` **RL** | [gun_controller.h:53](../game/squadfare/src/guns/gun_controller.h#L53) | `vector<string> loadout`†, `int slot`†, `float cooldown`†, `int heldPitch`†, `float trackedDeg`†, `float recoilDeg`†, `bool reaches`†, `const GunSpec* solvedGun`†, `vec3 solvedFrom`†, `vec3 solvedAt`†, `int sinceSolve`†, `int shots`†, `HeldGun held`† | `GunSystem::update`, `GunSystem::plan`, `aimSystem`, the HUD, the gun watches | Adds: `addAgentKit`. Changes: `GunSystem::update`, `StationScreen::purchase` (`loadout`), `gunPickupSystem` (`give`), `sf_weapon`, `sf_pitch` | [Runtime / Tag] |
| `Hurt` | [bot_knowledge.h:20](../game/squadfare/src/agents/brain/bot_knowledge.h#L20) | `float age`†, `EntityId by`† | `knowBot` | Adds, changes: the hit hook in `registerBotKnowledge`. Changes: `ai` brain (`age`) | [Runtime / Tag] |
| `Inventory` | [inventory.h:14](../game/squadfare/src/items/inventory.h#L14) | `map<string, int> resources`† | `knowBot`, `coinsOf`, the HUD, `StationScreen`, the economy watch | Adds: `addAgentKit` (`giveStartingAmmo`, constants in C++). Changes: `GunSystem::fire` (ammo), the pickup hook in dropped_item.cpp, actions' `use`, `BuildingMenus::press`, `Carry::store`, `StationScreen::purchase`, `sf_give` | [Runtime / Tag] |
| `PartVisual` | [torso.h:33](../game/squadfare/src/agents/visual/torso.h#L33) | none (tag) | `agentVisualSystem`, `meleeAttackSystem` (faces the aim) | Adds and removes: `agentVisualSystem` (`applyVisualMode`, from `VisualConfig`) | [Runtime / Tag] |
| `ProtoMesh` | [proto_mesh.h:16](../game/squadfare/src/agents/visual/proto_mesh.h#L16) | `string model`, `EntityId shown`†, `int sector`† | `protoMeshSystem`, `agentVisualSystem` | Adds and removes: `agentVisualSystem` (`applyVisualMode`, copied from `VisualConfig::protoMesh`). Changes: `protoMeshSystem` (also removes it when no model loads) | [Runtime / Tag] |
| `ShownVisual` | [agent_visual.h:19](../game/squadfare/src/agents/visual/agent_visual.h#L19) | `string id`† | `agentVisualSystem` | Adds, changes, removes: `agentVisualSystem` | [Runtime / Tag] |
| `Torso` | [torso.h:36](../game/squadfare/src/agents/visual/torso.h#L36) | `EntityId sprite`†, `const Sheet* sheet`†, `int pitch`†, `int legsSector`† | `torsoDrawSystem`, `torsoFacingSystem` (as a filter), the torso watches | Adds: `loadLayeredSprites`. Removes: `removeTorsoEntity`. Changes: `GunSystem::update` (`pitch`), `agentVisualSystem` (`legsSector`), `loadLayeredSprites` (`sheet`) | [Runtime / Tag] |
| `Wanderer` | [agent_factory.h:54](../game/squadfare/src/agents/agent_factory.h#L54) | none (tag) | The `sf_mobs` command and watch (count, clear) | Adds: `spawnWanderer` (the benchmark) | [Runtime / Tag] |

## Worth knowing

- **Close calls.** `Mover`, `Stamina`, `MeleeAttack`, `Spawner` and `TurretGun` mix design values with run-time state in
  one struct. They are listed as authored; the `†` fields are the part that would move out if they were ever split.
  `Respawn` and `Jetpack` count as authored because they hold design values, but those come from C++ defaults, not data
  files. `CameraRig` is the reverse: three design values, otherwise state.
- **Same name, two structs.** `Interactable` exists in both `dangine` and `squadfare`. Only the engine's is reflected, so
  an `"Interactable"` in a level's `"components"` block or in a tweak never reaches Squadfare's.
- **No Squadfare producer.** `Solid`, `Body`, `Portal`, `Sealed`, `Squash`, `Npc` and the engine's `Interactable` are added
  only by the parked sandbox. `flatland` and `overworld` each have a `portal` entry, but no Squadfare prefab spawns one.
- **Values with no effect.** `Carryable::canReposition` is set but never read. `VisualConfig::headMesh` is only compared,
  never drawn. `Upgradable::level` only limits further upgrades and shows in the menu.

## Not in the tables

Outside the two places scanned, but found on Squadfare's entities:

- **Private to a `.cpp`** (all run-time): `AiBrainState` (ai_brain.cpp), `BotVoice` (bot_callouts.cpp), `TeamPart`
  (building_parts.cpp), `BounceSound` (combat_sounds.cpp), `FlagCloth` (flag.cpp), `ShowcasePin` (showcase_mob.cpp).
- **Other engine headers**: `SceneNode`, `Intent`, `Controller`, `Movement`, `Visual`, `AgentBody`, `BodyState`, `Brain`,
  `Navigation`, `CameraObject`, `CameraLens`, `SoundEmitter`, `MusicPlayer`, `ScreenSprite`, `StayAwake`, `WaterVolume`.
- **Engine modules**: `Health`, `Hurtbox`, `SelfHit`, `Team`, `Projectile`, `Explosion` (combat); `Pickup`, `Collector`
  (loot); `Occupant`, `ProbedBody` (occupancy); `Sprite8` (sprites8); `Vehicle`, `VehicleRam`, `Riding` (vehicles).

Structs in Squadfare's headers that are never put on an entity (table rows such as `BuildingKind` and `GunSpec`, values such
as `MoveRules` and `HeldGun`, and classes such as `Combat` and `Placement`) are left out on purpose.
