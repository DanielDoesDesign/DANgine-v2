#include "guns/gun_controller.h"

#include "agents/movement/move_actions.h"
#include "agents/visual/torso.h"
#include "combat/combat_sounds.h"
#include "guns/fire_modes.h"
#include "guns/gun_aim.h"
#include "items/inventory.h"

#include <dangine/profiler.h>
#include <dangine/agent.h>
#include <dangine/combat/projectile.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/math.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <stdexcept>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kMuzzleHeight = 0.2f; // a gun with no model (and sf_fire): shots leave at the agents' middle (hurtbox height 0.4)
constexpr std::array<float, kGunPitchLevels> kPitchDegrees{-30.0f, -20.0f, -10.0f, 0.0f, 10.0f, 20.0f, 30.0f}; // GunController.PITCH_LEVELS

bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}

// The flat direction from the player to `target`, else the way the player faces.
std::optional<glm::vec3> flatAim(const Scene& scene, const Transform& t, const glm::vec3* target) {
    glm::vec3 dir(0.0f);
    if (target) dir = glm::vec3(target->x - t.position.x, 0.0f, target->z - t.position.z);
    else if (scene.player) dir = glm::vec3(-std::sin(scene.player->camera().yaw), 0.0f, -std::cos(scene.player->camera().yaw));
    if (glm::length(dir) < 1e-4f) return std::nullopt;
    return glm::normalize(dir);
}

// Where `shooter`'s shot of `gun` leaves and goes (fire and plan both).
std::optional<ShotPlan> shotFrom(const Scene& scene, EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg) {
    const Transform* t = scene.registry.get<Transform>(shooter);
    if (!t) return std::nullopt;
    const auto flat = flatAim(scene, *t, aim);
    if (!flat) return std::nullopt;
    const glm::vec3 at = aim ? *aim : t->position + *flat;
    if (!gun.model.empty()) { // from the muzzle of the gun in hand (its gun file's points), its way and its up
        const MuzzleFrame m = muzzleFrame(heldGunMatrix(scene, shooter, gun, math::headingDeg(*flat), pitchDeg), gun);
        return ShotPlan{&gun, m.at, m.forward, at, m.up};
    }
    // A gun with no model (no file): the agent's middle, along the aim.
    const float up = glm::radians(pitchDeg);
    return ShotPlan{&gun, t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + *flat * 0.3f,
                    glm::normalize(*flat * std::cos(up) + glm::vec3(0.0f, std::sin(up), 0.0f)), at};
}
CVar* g_maxHeight = nullptr;  // sf_aim_max_height
CVar* g_solveTicks = nullptr; // sf_aim_solve_ticks
} // namespace

PlayerAction gunSlotAction(int slot) {
    static const std::array<PlayerAction, kGunSlots> actions = [] {
        std::array<PlayerAction, kGunSlots> a{};
        for (int i = 0; i < kGunSlots; ++i) a[static_cast<std::size_t>(i)] = playerAction(std::format("slot_{}", i + 1));
        return a;
    }();
    return slot >= 1 && slot <= kGunSlots ? actions[static_cast<std::size_t>(slot - 1)] : -1;
}

const GunSpec* gunInTableSlot(int slot) {
    for (const GunSpec& g : gunSpecs())
        if (g.slot == slot) return &g;
    return nullptr;
}

GunController* possessedGuns(Scene& scene) { return scene.registry.get<GunController>(scene.playerEntity); }
const GunController* possessedGuns(const Scene& scene) { return scene.registry.get<GunController>(scene.playerEntity); }

// ---- GunController: one agent's guns ----

const GunSpec* GunController::inSlot(int s) const {
    if (loadout.empty()) return gunInTableSlot(s);
    if (s < 1 || s > static_cast<int>(loadout.size())) return nullptr;
    const std::string& id = loadout[static_cast<std::size_t>(s - 1)];
    for (const GunSpec& g : gunSpecs())
        if (!id.empty() && g.id == id) return &g;
    return nullptr;
}

bool GunController::select(int s) {
    if (!inSlot(s)) return false;
    if (slot != s) cooldown = 0.0f; // a fresh gun is ready
    slot = s;
    return true;
}

void GunController::setLoadout(const std::vector<std::string>& gunIds) {
    loadout = gunIds;
    if (loadout.empty()) loadout.push_back(""); // nothing bought: no guns, not all eight
    for (int s = 1; s <= static_cast<int>(loadout.size()); ++s)
        if (select(s)) return; // equip the first occupied slot
    slot = 1;
}

bool GunController::give(const std::string& gunId) {
    const GunSpec* gun = nullptr;
    for (const GunSpec& g : gunSpecs())
        if (g.id == gunId) gun = &g;
    if (!gun) return false;
    if (loadout.empty()) return select(gun->slot), true; // all eight already: just in hand
    auto at = std::find(loadout.begin(), loadout.end(), gunId);
    if (at == loadout.end()) at = std::find(loadout.begin(), loadout.end(), std::string());
    if (at == loadout.end()) at = loadout.insert(loadout.end(), std::string());
    *at = gunId;
    select(static_cast<int>(at - loadout.begin()) + 1);
    return true;
}

float GunController::pitchDegrees() const {
    if (heldPitch >= 0) return kPitchDegrees[static_cast<std::size_t>(std::clamp(heldPitch, 0, kGunPitchLevels - 1))];
    return std::clamp(trackedDeg + recoilDeg, -85.0f, 85.0f);
}

int GunController::pitch() const {
    const float deg = pitchDegrees();
    int best = kGunPitchFlat;
    for (int i = 0; i < kGunPitchLevels; ++i)
        if (std::abs(kPitchDegrees[static_cast<std::size_t>(i)] - deg) < std::abs(kPitchDegrees[static_cast<std::size_t>(best)] - deg)) best = i;
    return best;
}

namespace {

// _handle_slot_switch: the slot the intent asks for (a slot key or the brain's request; next / prev
// cycle through the occupied ones), equipped.
void switchSlot(GunController& g, const PlayerInput& in) {
    for (int s = 1; s <= kGunSlots; ++s)
        if (in.hit(gunSlotAction(s))) {
            g.select(s);
            return;
        }
    const bool next = in.hit(moveActions().nextGun), prev = in.hit(moveActions().prevGun);
    if (!next && !prev) return;
    std::vector<int> held; // the occupied slots, in order
    for (int s = 1; s <= std::max(kGunSlots, static_cast<int>(g.loadout.size())); ++s)
        if (g.inSlot(s)) held.push_back(s);
    if (held.empty()) return;
    const auto at = std::find(held.begin(), held.end(), g.slot);
    const int index = at == held.end() ? 0 : static_cast<int>(at - held.begin()), n = static_cast<int>(held.size());
    g.select(held[static_cast<std::size_t>((index + (next ? 1 : n - 1)) % n)]);
}

// The arm's angle for the gun in hand toward `aim` (gun_aim.h), this tick.
void track(Scene& scene, EntityId e, GunController& g, const glm::vec3* aim) {
    DANGINE_ZONE("gun track");
    ++g.sinceSolve;
    const GunSpec* gun = g.active();
    if (!gun || !aim) { g.trackedDeg = 0.0f, g.reaches = true; return; }
    const auto shot = shotFrom(scene, e, *gun, aim, 0.0f);
    if (!shot) return; // the point straight below: keep the last angle
    const glm::vec3 flat = shot->dir; // at pitch 0: the flat heading
    const glm::vec3 to = *aim - shot->muzzle;
    if (gunAim(gun->id).mode == AimMode::FirstBounce) {
        if (const cb::ProjectileSpec* spec = cb::findProjectile(gun->projectile)) {
            const float speed = gun->speed > 0.0f ? gun->speed : spec->speed; // projectile_launcher.cpp
            if (GunSystem::tooHighForArcs(shot->muzzle, *aim)) { // far above it (the jetpack): the formula, no flights
                const cb::LaunchAim open = cb::ballisticPitch(shot->muzzle, flat, speed, spec->gravity, *aim);
                g.trackedDeg = std::clamp(open.pitchDeg, -80.0f, 80.0f), g.reaches = open.reaches;
                g.solvedGun = nullptr; // back down: solved at once
                return;
            }
            // Solved again only when the gun, the muzzle or the point moved (a few launches each time),
            // and while they keep moving at most every sf_aim_solve_ticks ticks (the last answer meanwhile).
            const bool fresh = g.solvedGun != gun;
            if (!fresh && glm::length(g.solvedFrom - shot->muzzle) < 0.01f && glm::length(g.solvedAt - *aim) < 0.01f) return;
            if (!fresh && g.sinceSolve < (g_solveTicks ? g_solveTicks->asInt() : 0)) return;
            g.solvedGun = gun, g.solvedFrom = shot->muzzle, g.solvedAt = *aim, g.sinceSolve = 0;
            const cb::LaunchAim solved = cb::solveLaunchPitch(scene, *spec, shot->muzzle, flat, speed, *aim);
            g.trackedDeg = solved.pitchDeg, g.reaches = solved.reaches;
            return;
        }
    }
    g.reaches = true;
    g.trackedDeg = glm::degrees(std::atan2(to.y, std::max(glm::dot(to, flat), 0.05f))); // straight at it
}

// What the agent aims at: its intent's aim, the spot its AimController capped and put on the level.
const glm::vec3* aimOf(const PlayerInput& in) { return in.hasAim ? &in.aim : nullptr; }

} // namespace

// ---- GunSystem: the level's side ----

bool GunSystem::tooHighForArcs(const glm::vec3& muzzle, const glm::vec3& at) {
    const float limit = g_maxHeight ? g_maxHeight->asFloat() : 0.0f;
    return limit > 0.0f && muzzle.y - at.y > limit;
}

void GunSystem::init(Scene& scene, particles::ParticleSystem& particles) {
    particles_ = &particles;
    g_maxHeight = cvars().add("sf_aim_max_height", "12",
                              "Squadfare aim: above the aimed point by more than this (metres), a lobbing gun aims by the formula (no simulated flights) and its arc is not drawn; 0: never");
    g_solveTicks = cvars().add("sf_aim_solve_ticks", "6",
                               "Squadfare aim: while the shot keeps changing, a lobbing gun's launch angle is solved again at most every this many ticks (6: 10 a second)");
    registerProjectileLauncher();
    registerShotgun();
    registerLaserRifle();
    registerRepairGun();
    for (int s = 1; s <= kGunSlots; ++s) gunSlotAction(s); // the slot actions named before any intent is read
    Scene* sc = &scene;
    const auto mine = [sc] { return possessedGuns(*sc); };
    watch("sf_gun_slot", [mine] { const GunController* g = mine(); return g ? g->slot : 0; }, "Squadfare: the possessed agent's gun in hand, its slot 1..8 (0: no guns)");
    watch("sf_gun_cooldown", [mine] { const GunController* g = mine(); return g ? g->cooldown : 0.0f; }, "Squadfare: seconds until the possessed agent's gun fires again");
    watch("sf_gun_shots", [mine] { const GunController* g = mine(); return g ? g->shots : 0; }, "Squadfare: shots the possessed agent has fired");
    watch("sf_gun_pitch", [mine] { const GunController* g = mine(); return g ? g->pitch() : kGunPitchFlat; }, "Squadfare: the possessed agent's torso pitch column level 0..6 (3 flat, 6 the highest), nearest the arm's angle");
    watch("sf_gun_pitch_deg", [mine] { const GunController* g = mine(); return g ? g->pitchDegrees() : 0.0f; }, "Squadfare: the possessed agent's arm angle, degrees (+ up): tracked toward its aim, plus recoil");
    watch("sf_gun_recoil", [mine] { const GunController* g = mine(); return g ? g->recoilDeg : 0.0f; }, "Squadfare: the possessed agent's recoil climb now, degrees (the gun file's aim)");
    watch("sf_gun_reaches", [mine] { const GunController* g = mine(); return g && g->reaches ? 1.0 : 0.0; }, "Squadfare: 1 when the possessed agent's first_bounce gun can land its first bounce on its aimed point");

    Console& con = console();
    con.addCommand("sf_fire", "sf_fire [projectile] [x z]: launch a projectile (projectiles.csv) from the player, towards (x, z) or along the view",
                   [this, sc](const Console::Args& a, std::string& out) {
                       const GunController* g = possessedGuns(*sc);
                       const GunSpec* gun = g ? g->active() : nullptr;
                       const std::string what = a.size() > 1 ? a[1] : (gun && !gun->projectile.empty() ? gun->projectile : "disc");
                       glm::vec3 target(0.0f);
                       const bool aimed = a.size() > 3 && number(a[2], target.x) && number(a[3], target.z);
                       const EntityId e = fireFromPlayer(*sc, what, aimed ? &target : nullptr);
                       out += e ? std::format("entity {}\n", e) : std::format("can't fire '{}' (cb_list)\n", what);
                   });
    con.addCommand("sf_weapon", "sf_weapon [slot|id]: the possessed agent's gun in hand (1..8, or a guns.csv id)", [sc](const Console::Args& a, std::string& out) {
        GunController* g = possessedGuns(*sc);
        if (!g) return void(out += "nobody possessed with guns\n");
        if (a.size() > 1) {
            float n = 0.0f;
            int slot = number(a[1], n) ? static_cast<int>(n) : 0;
            for (const GunSpec& spec : gunSpecs())
                if (spec.id == a[1]) slot = spec.slot;
            if (!g->select(slot)) return void(out += std::format("no gun '{}'\n", a[1]));
        }
        const GunSpec* gun = g->active();
        out += gun ? std::format("{} {}\n", gun->slot, gun->name) : "none\n";
    });
    con.addCommand("sf_pitch", "sf_pitch [0..6|auto]: hold the possessed agent's arm at a pitch level (3 flat, 6 the highest: +30 degrees), or follow its aim again (auto, the default)",
                   [sc](const Console::Args& a, std::string& out) {
                       GunController* g = possessedGuns(*sc);
                       if (!g) return void(out += "nobody possessed with guns\n");
                       float n = 0.0f;
                       if (a.size() > 1 && a[1] == "auto") g->heldPitch = -1;
                       else if (a.size() > 1 && number(a[1], n)) g->heldPitch = std::clamp(static_cast<int>(n), 0, kGunPitchLevels - 1);
                       out += std::format("pitch {} ({:+.1f} degrees, {})\n", g->pitch(), g->pitchDegrees(), g->heldPitch >= 0 ? "held" : "auto");
                   });
}

void GunSystem::update(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    const PlayerAction shoot = moveActions().shoot;
    reg.each<GunController, Intent>([&](EntityId e, GunController& g, Intent& in) {
        switchSlot(g, in);
        const GunSpec* gun = g.active();
        const GunAim& aimRow = gunAim(gun ? gun->id : std::string());
        g.recoilDeg = std::max(0.0f, g.recoilDeg - aimRow.recoilRecover * dt); // always easing back, against each shot's kick
        const glm::vec3* aim = aimOf(in);
        track(scene, e, g, aim); // the arm's angle toward what it aims at
        if (Torso* torso = reg.get<Torso>(e)) torso->pitch = (kGunPitchLevels - 1) - g.pitch(); // column 0: the arm highest
        poseHeldGun(scene, e, g.held, gun, g.pitchDegrees());
        g.cooldown = std::max(0.0f, g.cooldown - dt);
        if (!gun || !in.holding(shoot) || g.cooldown > 0.0f) return;
        if (fire(scene, e, *gun, aim, g.pitchDegrees())) {
            g.cooldown = gun->interval, ++g.shots;
            g.recoilDeg = std::min(g.recoilDeg + aimRow.recoil, aimRow.recoilMax); // the kick, felt by the next shot
        }
    });
}

std::optional<ShotPlan> GunSystem::plan(const Scene& scene, EntityId shooter) const {
    const GunController* g = scene.registry.get<GunController>(shooter);
    const Intent* in = scene.registry.get<Intent>(shooter);
    const GunSpec* gun = g ? g->active() : nullptr;
    if (!gun || !in) return std::nullopt;
    return shotFrom(scene, shooter, *gun, aimOf(*in), g->pitchDegrees());
}

bool GunSystem::fire(Scene& scene, EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg) {
    const FireMode* mode = findFireMode(gun.fire);
    if (!mode || !particles_) return false;
    const auto planned = shotFrom(scene, shooter, gun, aim, pitchDeg);
    if (!planned) return false;
    const cb::Team* team = scene.registry.get<cb::Team>(shooter);
    Shot shot{scene, gun, shooter, team ? team->id : cb::kNoTeam, planned->muzzle, planned->dir, planned->aim, *particles_, planned->up};
    // _try_consume_ammo: a gun with an ammo type takes one from the shooter's inventory (none: free).
    if (Inventory* inv = scene.registry.get<Inventory>(shooter); inv && !gun.ammo.empty() && !inv->consume(gun.ammo, 1)) return false;
    if (!(*mode)(shot)) return false;
    playGunSound(scene, shooter, gun); // GunshotAudio.play() on every shot
    return true;
}

EntityId GunSystem::fireFromPlayer(Scene& scene, const std::string& projectile, const glm::vec3* target) {
    const Transform* t = scene.registry.get<Transform>(scene.playerEntity);
    if (!t || !cb::findProjectile(projectile)) return kNoEntity;
    const auto dir = flatAim(scene, *t, target);
    if (!dir) return kNoEntity;
    const cb::Team* team = scene.registry.get<cb::Team>(scene.playerEntity);
    const glm::vec3 muzzle = t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + *dir * 0.3f;
    return cb::fire(scene, projectile, muzzle, *dir, scene.playerEntity, team ? team->id : cb::kNoTeam);
}

} // namespace squadfare
