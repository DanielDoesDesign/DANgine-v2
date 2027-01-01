#include "scenes/level_state.h"
#include "scenes/scene_music.h"
#include "buildings/building.h"
#include "buildings/building_visual.h"
#include "buildings/economy.h"
#include "buildings/power.h"
#include "buildings/actions.h"
#include "buildings/team_assets.h"
#include "game_types/ctf.h"
#include "buildings/income.h"
#include "buildings/spawner/spawner.h"
#include "buildings/turret.h"
#include "agents/input/game_keys.h"
#include "agents/visual/torso.h"
#include "agents/visual/visual_config.h"
#include "agents/player_archetypes.h"
#include "camera/camera_rig.h"
#include "camera/zoom_keys.h"
#include "common/death.h"
#include "common/team.h"
#include "experimental/low_health_texels.h"
#include "agents/agent_factory.h"
#include "agents/brain/ai_brain.h"
#include "agents/brain/bot_knowledge.h"
#include "agents/brain/melee_enemy_brain.h"
#include "agents/brain/wander_brain.h"
#include "agents/debug/mob_commands.h"
#include "agents/debug/debug_boxes.h"
#include "agents/debug/movement_debug.h"
#include "agents/input/player_intent.h"
#include "agents/movement/move_actions.h"
#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/stats/stamina.h"
#include "agents/visual/agent_visual.h"
#include "agents/visual/character_looks.h"
#include "agents/visual/characters.h"
#include "guns/gun_looks.h"
#include "guns/projectiles/projectile_looks.h"
#include "agents/weapon/melee_attack.h"
#include "game_types/game_type.h"
#include "game_types/spawn_points.h"
#include "game_types/subject.h"
#include "gameplay_elements/flag.h"
#include "gameplay_elements/props.h"
#include "gameplay_elements/foliage.h"
#include "gameplay_elements/gun_pickup.h"
#include "gameplay_elements/showcase_mob.h"
#include "agents/respawn/respawn.h"
#include "items/inventory.h"
#include "ui/overlays/health_bars.h"
#include "ui/overlays/overlay_zoom.h"
#include "ui/overlays/player_tracker.h"
#include "ui/panels/log/log_panel.h"
#include "ui/panels/build_menu/build_menu.h"
#include "vehicles/bike.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/agent.h>
#include <dangine/camera/active_camera.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/console.h>
#include <dangine/levels.h>
#include <dangine/loot/pickup.h>
#include <dangine/light_prefabs.h>
#include <dangine/primitive_prefabs.h>
#include <dangine/water_prefabs.h>
#include <dangine/data_tables.h>
#include <dangine/vehicles/vehicle.h>
#include <dangine/profiler.h>
#include <dangine/prefabs.h>
#include <dangine/log.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/sleep.h>
#include <dangine/sprites8/sprites8.h>
#include <dangine/pixelcam/screen_sprite.h>
#include <dangine/tiles/tile_level.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cmath>
#include <format>
#include <string_view>
#include <utility>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
// Where a camera's view centre meets the ground plane at `height` (its own spot when it looks up or level).
glm::vec3 groundLookPoint(const Camera& camera, float height) {
    const glm::vec3 f = camera.forward();
    if (f.y > -0.01f) return camera.position;
    const float t = (height - camera.position.y) / f.y;
    return t > 0.0f ? camera.position + f * t : camera.position;
}
} // namespace

void LevelState::enter(Scene& scene) {
    scene_ = &scene;
    dangine::combat::clearSubscribers(); // the combat and loot hooks below hold this state's objects; a previous run's are gone
    dangine::loot::clearSubscribers();
    GameContext& ctx = *ctx_;
    pixelCamera_.attach(ctx.renderer);
    if (!hudPanels_.isOpen("hud")) {
        hudPanels_.define("hud", [this] { return hudMediator(hudSource_); }); // assets/ui/panels/hud.rml
        hudPanels_.open("hud");
        hudPanels_.define("build_menu", [this] { return buildMenuMediator(placement_, *scene_); }); // assets/ui/panels/build_menu.rml
        hudPanels_.open("build_menu");
        matchPanels_.match = &match_;
        hudPanels_.define("pre_game", [this] { return preGameMediator(matchPanels_); });   // assets/ui/panels/pre_game.rml
        hudPanels_.define("post_game", [this] { return postGameMediator(matchPanels_); }); // assets/ui/panels/post_game.rml
        hudPanels_.open("pre_game");
        hudPanels_.open("post_game");
        sharpPanels_.setHighResolution(true);
        sharpPanels_.define("weapons", [this] { return hudMediator(hudSource_); }); // assets/ui/panels/weapons.rml
        sharpPanels_.define("log", [] { return logMediator(); });                   // assets/ui/panels/log.rml
        sharpPanels_.open("log");
        sharpPanels_.open("weapons");
        log::write(log::Level::Info, "hud", "HUD Log display registered"); // HUDSetup.gd's _ready
    }
    registerHealthBars();
    registerOverlayZoom(); // sf_overlay_zoom (ui/overlays/overlay_zoom.h)
    registerPlayerTracker(scene, pixelCamera_); // the screen-layer test sprite over the player (H)
    // Sprites and blob shadows drawn on the pixel camera's texel grid: they step a texel at a time, with the ground.
    scene.drawSnap = [this](const glm::vec3& p) { return pixelCamera_.snapPoint(p); };
    flow_.attach();
    flowDemo_.attach(scene.registry);
    sprites8::registerSprites8(scene);
    registerTorso(scene);
    registerGameKeys(); // the sf_key_* bindings, the source's input map (agents/input/game_keys.h)
    registerZoomKeys();
    registerLowHealthTexels(scene); // experimental (experimental/low_health_texels.h)
    registerAimControllers(scene); // sf_aim_tilt, sf_aim_debug, sf_aim_predict, the sf_aim_* watches
    autoZoom_.init();              // sf_auto_zoom (the View panel)
    tiles::registerTileLevels(scene);        // tile maps (dangine_tiles): levels with "tiles": "maps/<name>.tiles"

    // The view (ThirdPersonCamera.gd): an ortho rig over the player, 30 degrees down, facing north-west.
    // A game entity (camera/camera_rig.h), made on every level load; here its watches.
    registerCameraRig(scene);
    // The possessed agent's aim spot (agents/weapon/aim_controller.h), however its intent got it.
    const auto spot = [this]() -> const AimController* {
        const AimController* a = scene_ ? scene_->registry.get<AimController>(scene_->playerEntity) : nullptr;
        return a && a->valid ? a : nullptr;
    };
    watch("cur_on", [spot] { return spot() ? 1.0 : 0.0; }, "1 when the possessed agent aims (the mouse on the picture)");
    watch("cur_x", [spot] { const AimController* a = spot(); return a ? a->target.x : 0.0f; }, "the possessed agent's aim spot, x");
    watch("cur_y", [spot] { const AimController* a = spot(); return a ? a->target.y : 0.0f; }, "the possessed agent's aim spot, y");
    watch("cur_z", [spot] { const AimController* a = spot(); return a ? a->target.z : 0.0f; }, "the possessed agent's aim spot, z");

    // Movement (docs/squadfare/movement.md): Squadfare's rules (the capsule, mass, run, dodge, lunge,
    // stamina) on the engine Player's body.
    std::string error;
    if (!loadMoveRules("agent", playerRules_, error)) log::warn("{}", error);
    if (const DataTable* t = dataTable("movement")) movementVersion_ = t->version();
    registerMovementDebug(scene);
    registerDebugBoxes(); // the state squares in the engine's AI helper (dbg_ai)
    registerMoverRules(); // "squadfare" (the player's), "squadfare_mob"
    // The player is an agent (agent.h): Squadfare's controller and movement rules, possessed.
    registerController("squadfare_player", [this](Agent& a, float) {
        Intent i;
        if (a.has<Frozen>()) return void(a.intent() = i); // the countdown holds the team still
        static_cast<PlayerInput&>(i) = playerIntent(input(), rigHeadingYaw(*scene_)) /* the keys follow a turn at once */;
        // The mouse half of G_playerInput: the cursor's ray on the flat plane through the body, the raw
        // spot; the agent's AimController caps it to its gun's radius and puts it on the level (aimSystem).
        if (const Transform* t = a.get<Transform>())
            if (const auto at = mouseAimSpot(cursorRay(aimCamera(), ctx_->renderer), t->position, aimPlane(aimCamera(), kMouseAimTilt))) {
                i.aim = *at;
                i.hasAim = true;
            }
        a.intent() = i;
    });
    // A level loads with nobody possessed (docs/design/LEVEL_START.md): the game mode makes the player.
    // Free roam (and CTF, Deathmatch, which play as it) at once, where the level put the Player (its
    // start; FreeRoamGameType.init's create_player); War on READY (team_game.h).
    scene.levelHooks.levelLoaded = [this](Scene& s) {
        combat_.levelLoaded();
        if (std::exchange(background_, false)) cvars().set("pc_zoom", playZoom_); // the last level's background camera let go
        const GameTypeId type = currentGameType();
        if (type == GameTypeId::None) spawnSubject(s, true); // a tool level: sf_subject at its middle
        else if (type != GameTypeId::War) spawnPlayer(s, s.player ? s.player->body().position : backgroundFocus(s), nullptr);
        spawnCameraRig(s, rigFocus(s)); // the view, made with each level: on the possessed agent, else the level's middle
        // With each level built: the playlist, from a random track and on at random (sf_music_random,
        // the settings panel's RANDOM MUSIC), else in order from its first.
        const EntityId music = addSceneMusic(s, "gameplay_music");
        if (const CVar* random = cvars().find("sf_music_random"); random && random->asBool())
            if (MusicPlayer* mp = s.registry.get<MusicPlayer>(music)) mp->shuffle = true;
    };
    teamGame_.spawnPlayer = [this](Scene& s, const glm::vec3& feet, const PlayerArchetype& arch) { spawnPlayer(s, feet, &arch); };
    registerSubject(scene, occ_, [this](Scene& s, const glm::vec3& feet) { spawnPlayer(s, feet, nullptr); });
    // The editor's Properties: a player_start picks the player's character from a dropdown.
    registerVisualChoices(); // the lists "characters" and the visuals table's dropdowns (visual_config.h)
    // The studio's Mockup tab: the agents and projectiles as reference looks, beside a design at their size.
    registerCharacterLooks();
    registerProjectileLooks();
    registerGunLooks();
    static const ParamSpec kStartParams[] = {
        {"visual", ParamKind::Choice, "", "the player's character (assets/data/characters.json; random picks one)", "characters"},
    };
    scene.prefabs.params = [](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == "player_start") return kStartParams;
        return {};
    };
    scene.levelHooks.entityParams = [this](Scene& s, EntityId, const nlohmann::json& entry, int) {
        if (entry.value("type", "") != "player_start") return;
        startVisual_ = entry.value("visual", std::string());
        if (VisualConfig* v = s.registry.get<VisualConfig>(s.playerEntity); v && !startVisual_.empty()) // live from the editor
            *v = {.system = kOnePiece, .visualType = v->visualType, .visualId = startVisual_};
    };
    // sf_visual: the player's character from the console.
    console().addCommand("sf_visual_set", "sf_visual_set <id|none>: the player's look now (none: its archetype's visual; else a one-piece characters.json id or random)",
                         [this](const Console::Args& a, std::string& out) {
                             VisualConfig* v = scene_->registry.get<VisualConfig>(scene_->playerEntity);
                             if (!v || a.size() < 2) return void(out += "usage: sf_visual_set <id>\n");
                             const PlayerArchetype* arch = findPlayerArchetype("");
                             if (a[1] == "none") *v = visualConfigFor(arch ? arch->id : "", kThreePiece); // its archetype's own
                             else *v = {.system = kOnePiece, .visualType = v->visualType, .visualId = a[1]};
                             out += "visual " + a[1] + "\n";
                         });

    registerOccupancy(scene, occ_); // before the first load: it resets the grid on every load
    nav_.attach(scene, flow_, occ_); // tile levels feed the occupancy grid and the flow fields
    // Mobs (agents/): their brains (the AI foundation, ai/brain.h), the factory's console commands.
    registerMeleeEnemyBrain(occ_);
    registerAiBrain(); // the AdvancedAIAgent's (allies and the enemy team)
    registerTaskCommands(scene); // sf_task: push a brain task
    registerBotKnowledge(scene); // what a bot knows (Hurt on hits, sf_bot)
    registerWanderBrain();
    registerMobCommands(scene, occ_);
    wakeRadius_ = cvars().add("sf_wake_radius", "60", "metres from the player beyond which mobs sleep (sleep.h)");
    watch("sf_tick_ms", [this] { return tickMs_; }, "Squadfare's update time last tick (ms)");
    registerBuildings(scene, occ_); // the level's buildings (buildings/building.h), before combat's death clean-up
    registerFlags(scene);           // the flags and flag stands (gameplay_elements/flag.h), chained after the buildings
    registerProps(scene);           // scenery from assets/data/props.csv: the tower (gameplay_elements/props.h)
    registerFoliage(scene);         // the maps' foliage sprites (gameplay_elements/foliage.h)
    registerSpawners(scene, occ_);  // their waves (buildings/spawner/spawner.h)
    registerTurrets(scene);         // buildings/turret.h
    registerEconomy(scene);         // team gems (buildings/economy.h)
    registerPower(scene);           // each team's power level (buildings/power.h)
    registerCtf(scene);             // capture the flag's flags and scores (game_types/ctf.h)
    registerTeamAssets(scene);      // sf_assets: a team's gems, power, buildings (buildings/team_assets.h)
    setBotOccupancy(&occ_);          // the war tree picks building spots on it (agents/brain/war_tree.h)
    registerActions(scene, occ_);   // sf_build, sf_use: any agent acts on its base as the player does (buildings/actions.h)
    // The editor's scene tree: everything on a side nests under its team, then its group folder
    // (PrefabRegistry::section): a Team component, or a spawn point's spawn_team1 / spawn_team2 group.
    scene.prefabs.section = [](const Registry& reg, EntityId e) -> std::string {
        int team = 0;
        if (const dangine::combat::Team* t = reg.get<dangine::combat::Team>(e)) team = t->id;
        else if (const SpawnPoint* sp = reg.get<SpawnPoint>(e))
            for (const std::string& g : sp->groups)
                if (g == "spawn_team1") team = kPlayerTeam;
                else if (g == "spawn_team2") team = kEnemyTeam;
        return team == kPlayerTeam ? "Team 1 (allies)" : team == kEnemyTeam ? "Team 2 (enemies)" : "";
    };
    registerIncome();               // buildings paying their team over time (buildings/income.h)
    vehicles::registerVehicles(scene); // the engine's vehicles: riding, throttle and steering (dangine_vehicles)
    registerBikes(scene);           // the "bike" prefab (vehicles/bike.h)
    registerGunPickups(scene);      // guns on the floor, walked onto (gameplay_elements/gun_pickup.h)
    registerShowcaseMobs(scene);    // mobs on display, held in place (gameplay_elements/showcase_mob.h)
    registerShowcaseBrain();
    interaction_.init(scene);
    buildingMenus_.init(scene); // the quick menus over buildings (ui/panels/building_menu)
    interaction_.onAction = [this](Scene&, EntityId what, const std::string& action) {
        if (action == "station") station_.open(); // interactable_UI: the Station_UI screen
        if (action == "ride") vehicles::mount(*scene_, what, scene_->playerEntity); // bike_interact.gd: enter_control
    };
    watch("sf_station_open", [this] { return station_.isOpen() ? 1.0 : 0.0; }, "Squadfare: the inventory station's loadout screen is open");
    console().addCommand("sf_give", "sf_give <item> <n>: add to the player's inventory (coin, bullets, grenades, discs)", [s = &scene](const Console::Args& a, std::string& out) {
        Inventory* inv = s->playerEntity != kNoEntity ? s->registry.get<Inventory>(s->playerEntity) : nullptr;
        if (a.size() < 3 || !inv) return void(out += "usage: sf_give <item> <n> (the player needs an inventory)\n");
        inv->add(a[1], std::atoi(a[2].c_str()));
        out += std::format("{} now {}\n", a[1], inv->get(a[1]));
    });
    placement_.init(scene, occ_);   // B: the turret ghost (buildings/placement.h)
    carry_.init(scene, placement_); // hold E: carry a resource node (interaction/carry.h)
    match_.init(scene);             // the match states (match/match.h)
    registerRespawn(scene);         // the player and AI agents die and come back
    registerSpawnPoints(scene);     // after the buildings' prefabs: spawn_point, the maps' spawn groups
    addLightPrefabs(scene);         // the engine's point_light and spot_light (light_prefabs.h)
    addPrimitivePrefabs(scene);     // the engine's box, sphere, cylinder and ramp (primitive_prefabs.h)
    addWaterPrefabs(scene);         // the engine's water (water_prefabs.h): Riverlands' river, BasicLevel's floor
    teamGame_.init(scene, playerRules_); // War: the teams (game_types/team_game.h)
    combat_.init(scene); // guns, projectiles, explosions, loot, particles (combat/combat.h)
    defineJetPlume(combat_.particles());
    const CVar* start = cvars().find("sf_start_level");
    const std::string level = start ? start->value : "riverlands";
    const bool direct = std::exchange(load_->direct, false);
    startSettings_ = std::exchange(load_->settings, {});
    *load_ = {.level = level};
    if (direct) { // straight in (the studio's picker, a tab's small level): the level built here, no bar
        load_->ok = loadLevel(scene, level);
        load_->finished = true;
        return;
    }
    ctx.scenes.go("loading"); // the loading state, over this one, builds it (scenes/loading_state.h)
}

void LevelState::updateView(float dt) {
    Input& in = input();
    cameraRigKeys(*scene_, in, dt); // Q/E turn, Up/Down pitch
    // The build menu's ghost follows the mouse's ray on the level (G_GhostPlacer: not the aim).
    pointerOnLevel_.reset();
    if (const auto ray = cursorRay(aimCamera(), ctx_->renderer))
        if (RayHit hit; scene_->world.collision.raycast(ray->origin, glm::normalize(ray->dir), 5000.0f, hit, false)) pointerOnLevel_ = hit.point;
    // The agents (agent.h): the player is an agent the local player possesses. Its controller turns the
    // keys and the cursor into its intent, Squadfare's movement rules shape it, its body moves by it.
    Scene& scene = *scene_;
    agentSystem(scene, dt);
    aimSystem(scene); // each agent's aim capped to its gun's radius, on the level (agents/weapon/aim_controller.h)
    vehicles::vehicleSystem(scene); // a ridden vehicle faces its heading (backing up too)
    staminaSystem(scene, dt);
    bodySystem(scene, dt);
    const std::optional<glm::vec3> observed = observer_.update(scene, in); // dead: an ally
    const bool nobody = !controlledAgent(scene).valid();
    backgroundView(nobody && currentGameType() == GameTypeId::War); // pre-game's: a tool level keeps its own zoom
    cameraRigFollow(scene, in, observed ? *observed : nobody ? backgroundFocus(scene) : playerFeet(), dt); // nobody possessed: the background camera
}

void LevelState::backgroundView(bool on) {
    if (on == background_) return;
    background_ = on;
    rigPullBack(*scene_, on);
    if (on) {
        const CVar* z = cvars().find("pc_zoom");
        playZoom_ = z ? z->value : "0";
        const CVar* far = cvars().find("sf_zoom_max"); // the play camera's farthest zoom: where G stops (the range is set in render)
        cvars().set("pc_zoom", far ? far->value : std::format("{:.2f}", pixelCamera_.zoomRange().y));
    } else {
        cvars().set("pc_zoom", playZoom_);
    }
}

void LevelState::spawnPlayer(Scene& s, const glm::vec3& feet, const PlayerArchetype* archetype) {
    const CVar* v = cvars().find("sf_visual"); // its look: the level's player_start "visual", else sf_visual
    spawnPlayerAgent(s, playerRules_, archetype, kPlayerTeam, startVisual_.empty() ? (v ? v->value : "") : startVisual_, feet);
    spawnPlayerTracker(s, ctx_->renderer);
}

Camera LevelState::aimCamera() const {
    // The camera the picture was drawn with: the pixel camera's last view before snapping (its zoom
    // sets the size), or the rig's own before the first frame.
    return viewDrawn_ ? pixelCamera_.windowCamera() : activeCamera(*scene_);
}

glm::vec3 LevelState::playerFeet() const {
    return ctx_->player.body().position;
}

// Back from the loading state: the level is there (or failed), and starts at the game's zoom. Taken
// by update and render both: the studio launched straight into a level stops the game, so render
// is the first to see it (taken in update only, the level was never drawn until play).
void LevelState::takeLoad() {
    if (!load_->finished) return;
    levelOk_ = load_->ok, load_->finished = false;
    if (const CVar* z = cvars().find("sf_zoom_default")) cvars().set("pc_zoom", z->value);
    for (const auto& [name, value] : std::exchange(startSettings_, {})) cvars().set(name, value); // a tool's start (a tab's zoom), after the game's own
}

// An edit of the movement row (agents/agent.json) (the Tables tab, a cell tweak, a reload) reaches the player at
// once, as sf_move_reload does; mobs take it as they spawn (agent_factory.cpp).
void LevelState::syncMoveRules() {
    const DataTable* t = dataTable("movement");
    if (!t || t->version() == movementVersion_) return;
    movementVersion_ = t->version();
    std::string error;
    if (!loadMoveRules("agent", playerRules_, error)) return log::warn("{}", error);
    applyPlayerMoveRules(*scene_, playerRules_);
}

void LevelState::update(Scene&, float dt) {
    takeLoad();
    syncMoveRules();
    if (load_->restart) { // the pause menu's LOAD: a new level state, built behind the loading screen
        load_->restart = false;
        ctx_->scenes.go("level");
        return;
    }
    if (!levelOk_) return;
    updateSubject(*scene_); // a tool level's subject picked since (the studio's Playground)
    const auto t0 = std::chrono::steady_clock::now();
    if (std::exchange(matchPanels_.ready, false)) match_.ready(); // the pre-game panel's READY (or Enter)
    if (const auto post = std::exchange(matchPanels_.choice, MatchPanels::Choice::None); post != MatchPanels::Choice::None) {
        if (post == MatchPanels::Choice::Return) return void(ctx_->scenes.go("menu")); // acknowledge_post_game: the level is freed
        if (match_.restart()) return; // PLAY AGAIN
    }
    if (match_.update(dt)) return; // R after a match: the level loaded again
    if (match_.over()) { // post-game: get_tree().paused; nobody possessed, the background camera (LEVEL_START.md)
        if (controlledAgent(*scene_).valid()) unpossess(*scene_);
        backgroundView(true);
        cameraRigFollow(*scene_, input(), backgroundFocus(*scene_), dt);
        return;
    }
    teamGame_.update(*scene_, match_.state()); // READY spawns both teams, the start frees them
    time_ += dt;
    Scene& scene = *scene_;
    const auto timed = [](const char* zone, auto&& run) { // a profiler zone (prof_on) round one system
        prof::Scope z(zone);
        run();
    };
    timed("view and agents", [&] { updateView(dt); });
    // The possessed agent's aim spot (carrying places there: start_agent_placement), and the mouse on
    // the level (the build menu's ghost).
    const AimController* aimed = scene.registry.get<AimController>(scene.playerEntity);
    const glm::vec3* cursor = aimed && aimed->valid ? &aimed->target : nullptr;
    const glm::vec3* pointer = pointerOnLevel_ ? &*pointerOnLevel_ : nullptr;
    timed("jet plume", [&] { jetPlumeSystem(scene, combat_.particles()); });
    timed("placement", [&] { placement_.update(placement_.building() ? pointer : cursor, playerFeet(), !hudPanels_.pointerOverPanel()); }); // before combat: a click builds instead of firing
    updatePlayerTracker(*scene_);
    timed("respawn", [&] {
        respawnSystem(scene, dt);
        dyingSystem(scene, dt); // the dead mobs' death action, then away
    });
    const bool playerDown = isDead(scene, scene.playerEntity);
    timed("interaction", [&] {
        // Riding (scene.playerEntity is the vehicle): E gets off (Vehicle.gd's _input: exit_control); the
        // interactables and carrying wait until then.
        const bool riding = scene.registry.has<vehicles::Vehicle>(scene.playerEntity);
        if (const PlayerInput* i = riding ? localIntent(scene) : nullptr; i && i->hit(moveActions().interact))
            vehicles::dismount(scene, scene.playerEntity);
        buildingMenus_.update(scene, !playerDown && !riding && !placement_.active()); // a building's quick menu has the keys while open (placing: the build menu has them)
        interaction_.update(scene, !playerDown && !riding && !buildingMenus_.open());
        carry_.update(scene, cursor, dt, !playerDown && !riding);
        if (!playerDown && !riding) gunPickupSystem(scene); // a gun stepped on
    });
    // The click is someone else's (placing a building, a panel under the pointer) or the player is
    // down: the possessed agent's trigger is let go before its guns read it.
    if (placement_.active() || playerDown || hudPanels_.pointerOverPanel() || sharpPanels_.pointerOverPanel() || buildingMenus_.pointerOverPanel() || station_.pointerOver())
        if (Intent* in = scene.registry.get<Intent>(scene.playerEntity); in && moveActions().shoot >= 0) {
            const std::uint32_t bit = 1u << moveActions().shoot;
            in->actionsHeld &= ~bit, in->actionsPressed &= ~bit;
        }
    timed("combat", [&] { combat_.update(scene, dt); }); // guns, projectiles, explosions, loot, particles
    timed("melee", [&] { meleeAttackSystem(scene, dt); });
    if (match_.spawnersOn()) timed("spawners", [&] { spawnerSystem(scene, occ_, dt); }); // the waves wait for the match
    powerSystem(scene, match_.state() != MatchState::Free); // each side's level (free play: none), before the buildings that need it (buildings/power.h)
    timed("turrets", [&] { turretSystem(scene, dt); });
    incomeSystem(scene, dt); // the gem extractors pay their teams
    buildingVisualSystem(scene); // a model per damage state
    buildingPreloadSystem(scene, dt); // the damaged states, loaded slowly after the level
    meleeDebugDraw(scene);       // the open melee hitboxes
    timed("agent visuals", [&] { agentVisualSystem(scene, dt, activeCamera(scene)); });
    timed("sleep", [&] { sleepSystem(scene, wakeRadius_->asFloat()); });
    timed("probed bodies", [&] { probedBodySystem(scene, occ_, dt); }); // the mobs' bodies, by their intents (agentSystem ran in updateView)
    showcaseMobSystem(scene, occ_); // the showcase level's mobs: made, and kept on their markers
    timed("navigation", [&] { nav_.tick(scene, dt); });
    timed("flow fields", [&] { flow_.tick(); flowDemo_.tick(dt); });
    tickMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void LevelState::render(Scene&, SceneFrame& f) {
    FrameContext& frame = f.frame;
    const Camera& camera = f.camera;
    const GameView mode = f.view;
    Renderer& r = frame.renderer;
    r.clear({scene_->world.view.clearColor, 1.0f});
    takeLoad();
    syncMoveRules(); // the studio's game is stopped: a table edit still shows on the player
    if (!levelOk_) return;
    if (mode == GameView::PixelTool) { // the studio's iso view, the pixel way: sized by its camera
        const Camera view = pixelCamera_.viewFrom(camera);
        scene_->drawnCamera = pixelCamera_.windowCamera(); // the editor picks with it
        drawLevel(*scene_, r, view, time_, cull_, true);
        tiles::drawTileGrid(r); // tl_grid, tl_chunks: in the studio's views too
        drawOccupancy(occ_);
        nav_.ensureField(*scene_);
        flow_.drawDebug(groundLookPoint(camera, playerFeet().y));
        combat_.draw(r, frame.alpha);
        return;
    }
    if (mode == GameView::Tool) { // a tool's camera, as the engine sizes the frame
        drawLevel(*scene_, r, camera, time_, cull_, true);
        tiles::drawTileGrid(r); // tl_grid, tl_chunks
        drawOccupancy(occ_); // occ_draw 1
        // ff_debug 1: the flow field's arrows on the debug layer, around where the camera looks.
        nav_.ensureField(*scene_);
        flow_.drawDebug(groundLookPoint(camera, playerFeet().y));
        combat_.draw(r, frame.alpha);
        return;
    }
    // The active iso camera (on the rig in play, free under the editor's Tab), blended between ticks;
    // the pixel camera zooms and snaps to texels round the point it looks at.
    auto* iso = cameraAs<IsoCamera>(*scene_, scene_->activeCamera);
    if (!iso) return;
    // The camera's zoom (the editor's wheel in Tab) goes to the pixel camera, which sizes the picture.
    if (CameraLens& lens = iso->lens(); lens.orthoHeight != rigOrthoHeight()) {
        pixelCamera_.zoomBy(std::log2(lens.orthoHeight / rigOrthoHeight()));
        lens.orthoHeight = rigOrthoHeight();
    }
    // In play the source's keys zoom (T / G) and set the resolution (Y / H); the wheel is the arm's
    // pitch (guns/gun_controller.h). In Tab the editor zooms the camera, above.
    // Following the player the zoom keeps to the game's range (sf_zoom_min / max: game settings); the
    // editor's camera (Tab) has the pixel camera's range and the game's both. The resolution cap
    // (sf_res_cap) holds in both.
    const CVar* lo = cvars().find("sf_zoom_min");
    const CVar* hi = cvars().find("sf_zoom_max");
    const CVar* cap = cvars().find("sf_res_cap");
    const float playMin = lo ? lo->asFloat() : -2.0f, playMax = hi ? hi->asFloat() : 1.0f;
    pixelCamera_.setMaxHeight(cap ? cap->asFloat() : 540.0f);
    if (mode == GameView::Play) {
        pixelCamera_.setZoomRange(playMin, playMax);
        zoomKeys(pixelCamera_, frame.dt, buildingMenus_.open()); // the D-pad drives an open quick menu
        autoZoom_.update(*scene_, pixelCamera_, frame.dt, !background_ && controlledAgent(*scene_).valid()); // sf_auto_zoom
        lowHealthTexels(*scene_, pixelCamera_); // experimental: below 50% health the world's texels grow
    } else {
        pixelCamera_.setZoomRange(std::min(playMin, pixelCamera_.config().zoomMin), std::max(playMax, pixelCamera_.config().zoomMax));
    }
    pixelCamera_.update(frame.dt); // the zoom eases (also in Tab, the game stopped)
    const Camera shown = iso->shownView();
    const glm::vec3 focus = shown.position + shown.forward() * iso->distance();
    const Camera view = pixelCamera_.view(focus, shown.yaw, shown.pitch);
    viewDrawn_ = true;
    scene_->drawnCamera = pixelCamera_.windowCamera(); // the editor picks with it
    const bool editing = mode == GameView::Edit;
    drawLevel(*scene_, r, view, time_, cull_, editing); // its own zone, "draw level"
    tiles::drawTileGrid(r); // tl_grid: on the tiles, under what stands on them (the tiles module)
    {
        DANGINE_ZONE("debug views");
        drawOccupancy(occ_); // occ_draw 1
        if (editing) nav_.ensureField(*scene_);
        flow_.drawDebug(focus);
        if (!editing) drawAimGizmo(*scene_, view); // sf_aim_debug (the possessed agent's)
        if (!editing) drawAimPrediction(*scene_, combat_.guns()); // sf_aim_predict (the possessed agent's shot)
    }
    {
        DANGINE_ZONE("combat draw");
        combat_.draw(r, frame.alpha);
    }
    if (!editing && f.hud) { // under the pause menu the machine mutes input: the HUD shows, its buttons hear nothing (a tool's view may hide it)
        DANGINE_ZONE("hud");
        placement_.draw(r);
        drawHud(r);
    }
}

void LevelState::drawHud(Renderer& renderer) {
    const Canvas2D r = renderer.hud(); // stage B7, in the pixel camera's screen canvas
    // What is anchored to the world goes on the overlays stage, under the HUD (the same canvas).
    const Canvas2D world = renderer.overlays();
    const glm::vec2 canvas = pixelCamera_.screenCanvas();
    drawHealthBars(world, *scene_, pixelCamera_); // the overlays (OverlayManager)
    interaction_.drawPrompt(world, *scene_, pixelCamera_); // PromptOverlay
    placement_.drawReason(world, pixelCamera_); // why the ghost may not build there
    pixelcam::drawScreenSprites(*scene_, pixelCamera_, world); // the tracker's bubble
    buildingMenus_.frame(world, canvas, *scene_, pixelCamera_); // the quick menu over the building near the player
    const glm::vec4 grey(0.75f, 0.75f, 0.8f, 1.0f);
    hudSource_ = {scene_, &match_};
    matchPanels_.mapName = scene_->world.title;
    if (match_.state() == MatchState::PreGame && input().pressed(Key::Return)) matchPanels_.ready = true; // Enter: READY
    hudPanels_.frame(r, canvas); // the HUD panel (hudUI.gd): currency and Commands, status, timer
    sharpPanels_.frame(r, canvas); // its WeaponHUD (slots 1..3) and the HUD log
    if (placement_.active()) r.drawText(canvas.x - 106.0f, canvas.y - 26.0f, "placing (Mouse 4)", grey);
    drawPlayerTrackerHud(r, canvas.x - 94.0f, 26.0f);
    const glm::ivec2 size = pixelCamera_.internalSize();
    r.drawText(6.0f, canvas.y - 14.0f, std::format("zoom {:+.2f}  {}x{}", pixelCamera_.zoom(), size.x, size.y), grey);
    combat_.drawNumbers(pixelCamera_, world); // damage numbers, on the overlays stage
    station_.draw(r, canvas, *scene_); // over the HUD
}


} // namespace squadfare
