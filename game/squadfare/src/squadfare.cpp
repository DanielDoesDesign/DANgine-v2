#include "squadfare.h"
#include "mobs.h"

#include <dangine/agent.h>
#include <dangine/area_stream.h>
#include <dangine/core_systems.h>
#include <dangine/dangine.h>
#include <dangine/console.h>
#include <dangine/levels.h>
#include <dangine/prefabs.h>
#include <dangine/log.h>
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>
#include <dangine/sleep.h>
#include <dangine/tiles/tile_level.h>

#include <nlohmann/json.hpp>

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <format>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
// --- Step 10: the player's sprite (dangine_sprites8) and blob shadow. ---------------------------------
// The Male adventurer when the dev-only sheets are packed (tools/sprites/pack_sprites.py), else the
// committed placeholder. Facing follows movement (as the source's SpriteManager); the camera yaw comes
// in as a parameter (the camera rig's eased yaw).
// Squadfare's characters (assets/data/characters.json, the source's AgentVisualDatabase): a visual id
// names sheets tried in order (the dev-only Premium sheets first), then the committed placeholder.
const nlohmann::json& characterDb() {
    static const nlohmann::json db = [] {
        std::ifstream f("assets/data/characters.json");
        nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
        if (j.is_discarded()) log::warn("squadfare: assets/data/characters.json does not parse");
        return j;
    }();
    return db;
}

// The ids the editor offers (the Choice list "characters"): every character, then "random".
std::vector<std::string> characterIds() {
    std::vector<std::string> ids;
    const nlohmann::json& db = characterDb();
    if (db.is_object() && db.contains("characters")) {
        for (const auto& [id, sheets] : db["characters"].items()) ids.push_back(id);
    }
    ids.push_back("random");
    return ids;
}

const sprites8::Sheet* characterSheet(Renderer& r, const std::string& id) {
    const nlohmann::json& db = characterDb();
    std::vector<std::string> paths;
    if (db.is_object() && db.contains("characters")) {
        const nlohmann::json& chars = db["characters"];
        std::string pick = id;
        if (pick == "random" && !chars.empty()) {
            auto it = chars.begin();
            std::advance(it, std::rand() % static_cast<int>(chars.size()));
            pick = it.key();
        }
        if (chars.contains(pick)) paths = chars[pick].get<std::vector<std::string>>();
        else log::warn("squadfare: no character '{}' in characters.json", id);
        paths.push_back(db.value("fallback", std::string("assets/sprites/test/placeholder.json")));
    } else {
        paths.push_back("assets/sprites/test/placeholder.json");
    }
    return sprites8::loadFirstSheet(r, paths);
}

// The sheet action for the movement state (dash for the dodge, attack for the lunge, jump in the air).
const char* actionFor(MoveState state, bool onGround) {
    if (!onGround && state != MoveState::Dodge) return "jump";
    switch (state) {
    case MoveState::Walking: return "walk";
    case MoveState::Running: return "run";
    case MoveState::Dodge: return "dash";
    case MoveState::Lunge: return "attack";
    default: return "idle";
    }
}

// --- The player's sprite (dangine_sprites8) and blob shadow: the character sf_visual names. ---------
void playerSprite(Scene& scene, float dt, float cameraYaw) {
    Registry& reg = scene.registry;
    const EntityId e = scene.playerEntity;
    if (!reg.has<Transform>(e) || !scene.renderer) return;
    static std::string shown;
    const Visual* visual = reg.get<Visual>(e); // the agent's Visual slot (the editor's dropdown, sf_visual)
    const std::string want = visual && !visual->id.empty() ? visual->id : "Male";
    if (!reg.has<sprites8::Sprite8>(e) || want != shown || !reg.get<sprites8::Sprite8>(e)->sheet) {
        const sprites8::Sheet* sheet = characterSheet(*scene.renderer, want);
        if (!sheet) return;
        shown = want;
        if (sprites8::Sprite8* s = reg.get<sprites8::Sprite8>(e)) {
            s->sheet = sheet;
            s->playing.clear();
        } else {
            reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = 3.14159265f}); // facing south, at the camera
            reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
            reg.add<BlobShadow>(e, {.radius = 0.12f});
        }
    }
    sprites8::Sprite8& s = *reg.get<sprites8::Sprite8>(e);
    if (scene.player) {
        const glm::vec3 v = scene.player->body().velocity;
        if (std::sqrt(v.x * v.x + v.z * v.z) > 0.2f) s.facingYaw = std::atan2(-v.x, -v.z);
        const Mover* m = reg.get<Mover>(e);
        s.action = actionFor(m ? m->state : MoveState::Idle, scene.player->body().onGround);
    }
    flashSystem(scene, dt);
    sprites8::sprites8System(scene, dt, cameraYaw);
}
} // namespace

bool Squadfare::init(GameContext& ctx) {
    ctx_ = &ctx;
    pixelCamera_.attach(ctx.renderer);
    flow_.attach();
    flowDemo_.attach(ctx.scene.registry);
    Scene& scene = ctx.scene;
    scene.prefabs.names = []() -> const std::vector<std::string_view>& {
        static const std::vector<std::string_view> none;
        return none; // Squadfare's prefabs arrive with its content
    };
    scene.prefabs.spawn = [](std::string_view, const glm::vec3&, float) { return kNoEntity; };
    registerAreaStream([] { return true; }); // small levels: every area at once
    sprites8::registerSprites8(scene);
    tiles::registerTileLevels(scene);        // tile maps (dangine_tiles): levels with "tiles": "maps/<name>.tiles"

    // The view (ThirdPersonCamera.gd): an ortho rig over the player, 30 degrees down, facing north-west.
    rig_.orthoHeight = 10.129f; // the source camera's size; in play the pixel camera's zoom sizes the view
    rig_.followRate = 2.0f;     // follow_speed
    rig_.setDirection(7, true);
    rig_.registerWatches();
    scene.cameraRig = &rig_;
    watch("cur_on", [this] { return cursorPoint_ ? 1.0 : 0.0; }, "1 when the free cursor points at the world");
    watch("cur_x", [this] { return cursorPoint_ ? cursorPoint_->x : 0.0f; }, "the world point under the free cursor, x");
    watch("cur_y", [this] { return cursorPoint_ ? cursorPoint_->y : 0.0f; }, "the world point under the free cursor, y");
    watch("cur_z", [this] { return cursorPoint_ ? cursorPoint_->z : 0.0f; }, "the world point under the free cursor, z");

    // Movement (docs/squadfare/movement.md): Squadfare's rules (the capsule, mass, run, dodge, lunge,
    // stamina) on the engine Player's body.
    std::string error;
    if (!loadMoveRules("player", playerRules_, error)) log::warn("{}", error);
    registerMovement(scene);
    // The player is an agent (agent.h): Squadfare's controller and movement rules, possessed.
    registerController("squadfare_player", [this](Agent& a, float) {
        Intent i;
        static_cast<PlayerInput&>(i) = playerIntent(input(), yawOfDirection(rig_.heading()));
        if (cursorPoint_) {
            i.aim = *cursorPoint_; // the lunge and the weapons aim at the cursor's ground point
            i.hasAim = true;
        }
        a.intent() = i;
    });
    registerMovementRules("squadfare", [](Agent& a, float dt) {
        if (Mover* m = a.get<Mover>()) moveTick(a.intent(), a.body().controller(), *m, a.get<Stamina>(), dt);
        if (Jetpack* j = a.get<Jetpack>()) jetTick(a.intent(), *j, dt);
    });
    scene.levelHooks.playerArrived = [this](Scene& s) {
        const Agent player = makeAgent(s, s.playerEntity, {.controller = "squadfare_player", .movement = "squadfare"});
        possess(s, player);
        addPlayerMover(s, playerRules_); // the capsule, mass and speeds on its body; Mover, Stamina
        // What it looks like: the level's player_start "visual", else sf_visual.
        const CVar* v = cvars().find("sf_visual");
        s.registry.add<Visual>(s.playerEntity, {startVisual_.empty() ? (v ? v->value : "Male") : startVisual_});
    };
    // The editor's Properties: a player_start picks the player's character from a dropdown.
    registerParamChoices("characters", characterIds);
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
        if (Visual* v = s.registry.get<Visual>(s.playerEntity); v && !startVisual_.empty()) v->id = startVisual_; // live from the editor
    };
    // sf_visual: the player's character from the console.
    console().addCommand("sf_visual_set", "sf_visual_set <id>: the player's character now (characters.json id or random)",
                         [this](const Console::Args& a, std::string& out) {
                             Visual* v = ctx_->scene.registry.get<Visual>(ctx_->scene.playerEntity);
                             if (!v || a.size() < 2) return void(out += "usage: sf_visual_set <id>\n");
                             v->id = a[1];
                             out += "visual " + a[1] + "\n";
                         });

    registerOccupancy(scene, occ_); // before the first load: it resets the grid on every load
    registerMobs(scene, occ_);
    wakeRadius_ = cvars().add("sf_wake_radius", "60", "metres from the player beyond which mobs sleep (sleep.h)");
    watch("sf_tick_ms", [this] { return tickMs_; }, "Squadfare's update time last tick (ms)");
    combat_.init(scene); // weapons, loot, particles (combat.h)
    // The jetpack's plume: a few hot puffs a tick, thrown down from the back.
    combat_.particles().define({.name = "jet", .count = 2, .speedMin = 1.5f, .speedMax = 3.0f, .lifeMin = 0.15f,
                                .lifeMax = 0.3f, .sizeStart = 0.06f, .sizeEnd = 0.02f, .colorStart = {1.0f, 0.9f, 0.4f, 1.0f},
                                .colorEnd = {0.8f, 0.25f, 0.05f, 1.0f}, .gravity = 0.0f, .drag = 2.0f,
                                .direction = {0.0f, -1.0f, 0.0f}, .spread = 15.0f});
    const CVar* start = cvars().find("sf_start_level");
    levelOk_ = loadLevel(scene, start ? start->value : "riverlands");
    rig_.setTarget(playerFeet(), true);
    return true;
}

void Squadfare::updateView(float dt) {
    Input& in = input();
    if (in.pressed(Key::Q)) rig_.turn(-1); // counter-clockwise
    if (in.pressed(Key::E)) rig_.turn(+1); // clockwise
    constexpr float kPitchSpeed = 1.0f;    // rad/s (keyboard_rotation_speed at the camera's zoom)
    if (in.down(Key::Up)) rig_.addPitch(-kPitchSpeed * dt);  // steeper
    if (in.down(Key::Down)) rig_.addPitch(kPitchSpeed * dt); // flatter
    cursorPoint_.reset();
    // The ray goes through the camera the picture was drawn with: the pixel camera's last view before
    // snapping (its zoom sets the size), or the rig's own before the first frame.
    if (const auto ray = cursorRay(viewDrawn_ ? pixelCamera_.unsnapped() : rig_.camera(), ctx_->renderer)) {
        cursorPoint_ = groundPoint(*ray, playerFeet().y); // the floor the player stands on
    }
    // The agents (agent.h): the player is an agent the local player possesses. Its controller turns the
    // keys and the cursor into its intent, Squadfare's movement rules shape it, its body moves by it.
    Scene& scene = ctx_->scene;
    agentSystem(scene, dt);
    staminaSystem(scene, dt);
    movementSystem(scene, dt); // movers with a plain Body (none yet)
    bodySystem(scene, dt);
    rig_.setTarget(playerFeet());
    rig_.update(dt);
}

glm::vec3 Squadfare::playerFeet() const {
    return ctx_->player.body().position;
}

void Squadfare::update(float dt) {
    if (!levelOk_) return;
    const auto t0 = std::chrono::steady_clock::now();
    time_ += dt;
    updateView(dt);
    if (const float wheel = input().mouseWheel(); wheel != 0.0f) pixelCamera_.zoomBy(-0.5f * wheel); // away: zoom in
    pixelCamera_.update(dt);
    if (const Jetpack* jet = ctx_->scene.registry.get<Jetpack>(ctx_->scene.playerEntity); jet && jet->jetting)
        combat_.particles().burst("jet", playerFeet() + glm::vec3(0.0f, 0.25f, 0.0f), groundBelow(ctx_->scene, playerFeet()));
    combat_.update(ctx_->scene, dt, cursorPoint_ ? &*cursorPoint_ : nullptr); // projectiles, explosions, loot, particles
    playerSprite(ctx_->scene, dt, rig_.yaw());
    sleepSystem(ctx_->scene, wakeRadius_->asFloat());
    wanderSystem(ctx_->scene, dt);
    probedBodySystem(ctx_->scene, occ_, dt);
    flow_.tick();
    flowDemo_.tick(dt);
    tickMs_ = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

void Squadfare::render(FrameContext& frame, const Camera& camera, bool editing) {
    Renderer& r = frame.renderer;
    r.clear({ctx_->scene.world.view.clearColor, 1.0f});
    if (!levelOk_) return;
    if (editing) { // the editor's camera, as the engine sizes the frame
        drawLevel(ctx_->scene, r, camera, time_, cull_, editing);
        drawOccupancy(occ_); // occ_draw 1
        combat_.draw(r, frame.alpha);
        return;
    }
    // The rig follows and turns (blended between ticks); the pixel camera zooms and snaps to texels.
    const glm::vec3 feet = rig_.viewTarget();
    const Camera view = pixelCamera_.view(feet, rig_.viewYaw(), rig_.pitch());
    viewDrawn_ = true;
    drawLevel(ctx_->scene, r, view, time_, cull_, false);
    drawOccupancy(occ_); // occ_draw 1
    flow_.drawDebug(feet);
    combat_.draw(r, frame.alpha);
    drawHud(r);
}

void Squadfare::drawHud(Renderer& r) {
    pixelCamera_.beginScreenUI();
    const glm::vec2 canvas = pixelCamera_.screenCanvas();
    const glm::vec4 white(1.0f), grey(0.75f, 0.75f, 0.8f, 1.0f), fuel(1.0f, 0.6f, 0.15f, 1.0f), dark(0.1f, 0.1f, 0.12f, 1.0f);
    r.drawText(6.0f, 6.0f, "SQUADFARE", white);
    const glm::ivec2 size = pixelCamera_.internalSize();
    r.drawText(6.0f, canvas.y - 14.0f, std::format("zoom {:+.2f}  {}x{}", pixelCamera_.zoom(), size.x, size.y), grey);
    if (const Jetpack* jet = ctx_->scene.registry.get<Jetpack>(ctx_->scene.playerEntity)) { // the fuel bar
        constexpr float w = 60.0f, h = 4.0f, x = 6.0f, y = 20.0f;
        r.drawRect(x - 1.0f, y - 1.0f, w + 2.0f, h + 2.0f, dark);
        r.drawRect(x, y, w * jet->fuel / jet->fuelMax, h, fuel);
    }
    combat_.drawNumbers(pixelCamera_, r);
    pixelCamera_.endScreenUI();
}

GameRun gameRun(bool studio) {
    // Registered here, before the engine reads the command line, so "+sf_start_level <name>" applies
    // before init loads it (the scenarios start in sf_test).
    cvars().add("sf_visual", "Male", "the player's character: an id in assets/data/characters.json (Male, Female, MaleNoGun, ... or random)");
    cvars().add("sf_start_level", "riverlands", "the level Squadfare opens at start (assets/maps/<name>.json)");
    GameRun run;
    run.app.title = studio ? "Squadfare Editor" : "Squadfare";
    run.app.imguiLayoutFile = studio ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return run;
}

} // namespace squadfare
