# One agent kit: the player and the bots on one architecture

Status: **in progress** (2026-12-31): steps 2 and 3 built, handed over to play; step 4 next. Found while building the studio's Playground.

## Why

In the source, `PlayerAgent.tscn` and `AdvancedAIAgent.tscn` both instance `agent.tscn` (one
`agent.gd`, one tick) and differ only in the slot scenes plugged in:

| Slot | Player | Advanced AI bot |
|---|---|---|
| movement | player_movement | player_movement |
| weapons | player_weapons | player_weapons |
| visual | concept_player_visual | concept_player_visual |
| respawn | Respawn | Respawn |
| intent written by | the input state (`AgentInputState`) | `brain_system` (ai_brain.gd) |
| interaction | player_interaction_system (the `AimController` and its gizmo) | none |
| inventory | Inventory | none |
| navigation | none | navigation_navmesh |

The `AimController` is driven only by its agent's intent: each physics tick `agent.gd` calls
`aim_controller.apply_aim(intent.aim_angle, intent.aim_distance)`. The input side
(`G_playerInput.get_aim_input`: the mouse on the corrected plane, or the stick) and the brains write
the aim into the intent (`set_aim_polar`).

The port drifted from that:

- Two assemblies: `wirePlayer` and `spawnAiAgent` (agents/agent_factory.cpp) duplicate the bundle,
  and the player's health, team, inventory and respawn are added in combat.cpp (71-82).
- Two gun systems: the player's `GunController` fires from `scene.playerEntity` at the cursor's
  ground point and sets the player's torso pitch; bots used `GunHand`, driven by their intent. The
  gun drawn in hand followed `playerEntity` (fixed by step 2).
- The aim is a level singleton (`LevelState::aim_`, `cursorPoint_`) fed by the cursor ray, holding
  the mouse half of `G_playerInput`; no agent owns it.

The user's rule: every agent (the player, every Advanced AI bot) is the same architecture; only the
wiring differs. The studio's Agents tab is meant to expose that (any agent's slots, and who writes
its intent).

## Steps

1. **Done** (with LEVEL_START.md step 3): `addAgentKit` in agent_factory, used by `spawnPlayerAgent`
   and `spawnAiAgent`; the player's combat block left combat.cpp. **One agent kit** (game). `assembleAgent(scene, e, kit)` builds the player and the bots; the kit
   holds only the wiring differences above. `wirePlayer`, `spawnAiAgent` and combat.cpp's player
   block go through it. Possession alone stays player-only: the camera, the ears, the HUD, the
   click to respawn.
2. **Built** (2026-12-31, to play). **Guns by intent** (game). Every kit agent (the player and the
   Advanced AI bots) has a `GunController` component, added by `addAgentKit` as the source's
   player_weapons.tscn; `GunSystem` runs them all from each agent's intent. `GunHand` and `GunVisual`
   are gone. Slot requests (`weapon_slot_requested`) are named intent actions: `slot_1`..`slot_8`
   (keys 1..3: `sf_key_slot_1..3`; the HUD's slot buttons press them), `next_gun` / `prev_gun` (= and
   -, the wheel); a bot's brain asks for its slot the same way. Fire is `shoot` held; a blocked click
   (placing, a panel, the player down) lets go of the possessed agent's trigger. Pitch is not an
   input (unlike the source's `pitch_index`): each controller works the arm's angle out per gun
   (gun_aim.h) toward its agent's aim; the torso and the gun in hand follow per agent. The HUD, the
   station, the pickups, the aim arc and the commands use the possessed agent's controller
   (`possessedGuns`). (`GunController::ground`, left from it, went with step 3.)
3. **Built** (2026-12-31, to play). Every kit agent has an `AimController` component
   (agents/weapon/aim_controller.h; the source's bots had none: everyone gets the same limits). The
   aim is one spot on the ground: the angle and distance from the body in the intent, the distance
   capped by the gun in hand's aim radius (the source's `aim_radius`, each gun file's aim `radius`:
   disc 10, mortar 10, laser 8, plasma 6, repair 6, grenade 4, shotgun 3, machine gun 1), dropped onto
   the level below (the controller's "ray cast"), written back into the intent: the facing, the lunge,
   the guns (their arm angle works back from it), the torso and the arc read it. The mouse only makes
   that spot: the cursor's ray on a flat plane through the body (tilt 0 with the mouse;
   `sf_aim_tilt` 0.3 is the controller's, step 4). `LevelState` dropped `aim_` and `cursorPoint_`;
   the build menu's ghost keeps the mouse's ray on the level (G_GhostPlacer), carrying places at the
   aim spot (start_agent_placement). The camera's auto zoom (TexelatedCamera: speed pullback, the aim
   spot kept in frame) is ported as `sf_auto_zoom`, a View panel toggle, off by default as in the
   source (camera/auto_zoom.h). The stick moved to step 4.
   The plan as written: **Aim by intent** (game). The input side turns the mouse (corrected plane) or the stick
   (`_get_controller_aim_direct`: rotated -45 degrees, 1.5 to 3 m, 0.15 rad angle deadzone, held on
   release) into the aim and writes it into the intent. The `AimController` becomes a component in
   the interaction slot, reading only its agent's intent: it places the target, sets the facing,
   draws its gizmo. `LevelState` drops `aim_` and `cursorPoint_`. The intent keeps the engine's
   world-point aim (`PlayerInput::aim`); the controller turns it into angle and distance.
4. **Stick commands and a scripted pad** (engine), **a pad controller** (game). `InputCommand`
   gains an `Axis` kind (a stick and a 2D value); `ActionState` keeps each stick. A scripted player
   queues commands for its own player slot (the aim stick sweeping; later fire, walk). A
   `squadfare_pad` controller fills an agent's intent from a slot's actions through the same input
   code as a real pad. The studio's Playground runs its agent on it: no mouse, no raycast.
5. Note the gap in port/AUDIT.md.

Steps 1 to 3 refactor the player's core paths; one at a time, each handed over to play.
