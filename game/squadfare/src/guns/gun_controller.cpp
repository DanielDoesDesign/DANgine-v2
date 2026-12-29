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
constexpr float kMuzzleHeight = 0.2f; // shots leave at the agents' middle (hurtbox height 0.4)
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
    const float up = glm::radians(pitchDeg);
    return ShotPlan{&gun, t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + *flat * 0.3f,
                    glm::normalize(*flat * std::cos(up) + glm::vec3(0.0f, std::sin(up), 0.0f)), aim ? *aim : t->position + *flat};
}
CVar* g_maxHeight = nullptr;  // sf_aim_max_height
CVar* g_solveTicks = nullptr; // sf_aim_solve_ticks
} // namespace

bool GunController::tooHighForArcs(const glm::vec3& muzzle, const glm::vec3& at) {
    const float limit = g_maxHeight ? g_maxHeight->asFloat() : 0.0f;
    return limit > 0.0f && muzzle.y - at.y > limit;
}

void GunController::init(Scene& scene, particles::ParticleSystem& particles) {
    particles_ = &particles;
    g_maxHeight = cvars().add("sf_aim_max_height", "12",
                              "Squadfare aim: above the aimed point by more than this (metres), a lobbing gun aims by the formula (no simulated flights) and its arc is not drawn; 0: never");
    g_solveTicks = cvars().add("sf_aim_solve_ticks", "6",
                               "Squadfare aim: while the shot keeps changing, a lobbing gun's launch angle is solved again at most every this many ticks (6: 10 a second)");
    registerProjectileLauncher();
    registerShotgun();
    registerLaserRifle();
    registerRepairGun();
    watch("sf_gun_slot", [this] { return slot_; }, "Squadfare: the gun in hand, its slot 1..8");
    watch("sf_gun_cooldown", [this] { return cooldown_; }, "Squadfare: seconds until the gun in hand fires again");
    watch("sf_gun_shots", [this] { return shots_; }, "Squadfare: shots the player has fired");
    watch("sf_gun_pitch", [this] { return pitch(); }, "Squadfare: the torso's pitch column level 0..6 (3 flat, 6 the highest), nearest the arm's angle");
    watch("sf_gun_pitch_deg", [this] { return pitchDegrees(); }, "Squadfare: the arm's angle, degrees (+ up): tracked toward the cursor's ground point, plus recoil");
    watch("sf_gun_recoil", [this] { return recoilDeg_; }, "Squadfare: the gun's recoil climb now, degrees (gun_aim.csv)");
    watch("sf_gun_reaches", [this] { return reaches_ ? 1.0 : 0.0; }, "Squadfare: 1 when a first_bounce gun can land its first bounce on the cursor's point");
    watch("sf_aim_ground_on", [this] { return ground_ ? 1.0 : 0.0; }, "Squadfare: 1 when the cursor's ray meets the level (the guns aim at that point)");
    watch("sf_aim_ground_x", [this] { return ground_ ? ground_->x : 0.0f; }, "Squadfare: the level's point under the cursor, x");
    watch("sf_aim_ground_y", [this] { return ground_ ? ground_->y : 0.0f; }, "Squadfare: the level's point under the cursor, y (its height)");
    watch("sf_aim_ground_z", [this] { return ground_ ? ground_->z : 0.0f; }, "Squadfare: the level's point under the cursor, z");

    Scene* sc = &scene;
    Console& con = console();
    con.addCommand("sf_fire", "sf_fire [projectile] [x z]: launch a projectile (projectiles.csv) from the player, towards (x, z) or along the view",
                   [this, sc](const Console::Args& a, std::string& out) {
                       const GunSpec* gun = active();
                       const std::string what = a.size() > 1 ? a[1] : (gun && !gun->projectile.empty() ? gun->projectile : "disc");
                       glm::vec3 target(0.0f);
                       const bool aimed = a.size() > 3 && number(a[2], target.x) && number(a[3], target.z);
                       const EntityId e = fireFromPlayer(*sc, what, aimed ? &target : nullptr);
                       out += e ? std::format("entity {}\n", e) : std::format("can't fire '{}' (cb_list)\n", what);
                   });
    con.addCommand("sf_weapon", "sf_weapon [slot|id]: the gun in hand (1..8, or a guns.csv id)", [this](const Console::Args& a, std::string& out) {
        if (a.size() > 1) {
            float n = 0.0f;
            int slot = number(a[1], n) ? static_cast<int>(n) : 0;
            for (const GunSpec& g : gunSpecs())
                if (g.id == a[1]) slot = g.slot;
            if (!select(slot)) return void(out += std::format("no gun '{}'\n", a[1]));
        }
        const GunSpec* g = active();
        out += g ? std::format("{} {}\n", g->slot, g->name) : "none\n";
    });
    con.addCommand("sf_pitch", "sf_pitch [0..6|auto]: hold the arm at a pitch level (3 flat, 6 the highest: +30 degrees), or follow the cursor again (auto, the default)",
                   [this](const Console::Args& a, std::string& out) {
                       float n = 0.0f;
                       if (a.size() > 1 && a[1] == "auto") manualPitch_ = false;
                       else if (a.size() > 1 && number(a[1], n)) pitch_ = std::clamp(static_cast<int>(n), 0, kGunPitchLevels - 1), manualPitch_ = true;
                       out += std::format("pitch {} ({:+.1f} degrees, {})\n", pitch(), pitchDegrees(), manualPitch_ ? "held" : "auto");
                   });
}

const GunSpec* GunController::active() const { return inSlot(slot_); }

const GunSpec* GunController::bySlot(int slot) const {
    for (const GunSpec& g : gunSpecs())
        if (g.slot == slot) return &g;
    return nullptr;
}

const GunSpec* GunController::inSlot(int slot) const {
    if (loadout_.empty()) return bySlot(slot);
    if (slot < 1 || slot > static_cast<int>(loadout_.size())) return nullptr;
    const std::string& id = loadout_[static_cast<std::size_t>(slot - 1)];
    for (const GunSpec& g : gunSpecs())
        if (!id.empty() && g.id == id) return &g;
    return nullptr;
}

bool GunController::select(int slot) {
    if (!inSlot(slot)) return false;
    if (slot_ != slot) cooldown_ = 0.0f; // a fresh gun is ready
    slot_ = slot;
    return true;
}

void GunController::setLoadout(const std::vector<std::string>& gunIds) {
    loadout_ = gunIds;
    if (loadout_.empty()) loadout_.push_back(""); // nothing bought: no guns, not all eight
    for (int s = 1; s <= static_cast<int>(loadout_.size()); ++s)
        if (select(s)) return; // equip the first occupied slot
    slot_ = 1;
}

bool GunController::give(const std::string& gunId) {
    const GunSpec* gun = nullptr;
    for (const GunSpec& g : gunSpecs())
        if (g.id == gunId) gun = &g;
    if (!gun) return false;
    if (loadout_.empty()) return select(gun->slot), true; // all eight already: just in hand
    auto at = std::find(loadout_.begin(), loadout_.end(), gunId);
    if (at == loadout_.end()) at = std::find(loadout_.begin(), loadout_.end(), std::string());
    if (at == loadout_.end()) at = loadout_.insert(loadout_.end(), std::string());
    *at = gunId;
    select(static_cast<int>(at - loadout_.begin()) + 1);
    return true;
}

float GunController::pitchDegrees() const {
    if (manualPitch_) return kPitchDegrees[static_cast<std::size_t>(std::clamp(pitch_, 0, kGunPitchLevels - 1))];
    return std::clamp(trackedDeg_ + recoilDeg_, -85.0f, 85.0f);
}

int GunController::pitch() const {
    const float deg = pitchDegrees();
    int best = kGunPitchFlat;
    for (int i = 0; i < kGunPitchLevels; ++i)
        if (std::abs(kPitchDegrees[static_cast<std::size_t>(i)] - deg) < std::abs(kPitchDegrees[static_cast<std::size_t>(best)] - deg)) best = i;
    return best;
}

void GunController::track(Scene& scene) {
    DANGINE_ZONE("gun track");
    ++sinceSolve_;
    const GunSpec* gun = active();
    if (!gun || !ground_) { trackedDeg_ = 0.0f, reaches_ = true; return; }
    const auto shot = shotFrom(scene, scene.playerEntity, *gun, &*ground_, 0.0f);
    if (!shot) return; // the point straight below: keep the last angle
    const glm::vec3 flat = shot->dir; // at pitch 0: the flat heading
    const glm::vec3 to = *ground_ - shot->muzzle;
    if (gunAim(gun->id).mode == AimMode::FirstBounce) {
        if (const cb::ProjectileSpec* spec = cb::findProjectile(gun->projectile)) {
            const float speed = gun->speed > 0.0f ? gun->speed : spec->speed; // projectile_launcher.cpp
            if (tooHighForArcs(shot->muzzle, *ground_)) { // far above it (the jetpack): the formula, no flights
                const cb::LaunchAim open = cb::ballisticPitch(shot->muzzle, flat, speed, spec->gravity, *ground_);
                trackedDeg_ = std::clamp(open.pitchDeg, -80.0f, 80.0f), reaches_ = open.reaches;
                solvedGun_ = nullptr; // back down: solved at once
                return;
            }
            // Solved again only when the gun, the muzzle or the point moved (a few launches each time),
            // and while they keep moving at most every sf_aim_solve_ticks ticks (the last answer meanwhile).
            const bool fresh = solvedGun_ != gun;
            if (!fresh && glm::length(solvedFrom_ - shot->muzzle) < 0.01f && glm::length(solvedAt_ - *ground_) < 0.01f) return; // (reaches_ as solved)
            if (!fresh && sinceSolve_ < (g_solveTicks ? g_solveTicks->asInt() : 0)) return;
            solvedGun_ = gun, solvedFrom_ = shot->muzzle, solvedAt_ = *ground_, sinceSolve_ = 0;
            const cb::LaunchAim solved = cb::solveLaunchPitch(scene, *spec, shot->muzzle, flat, speed, *ground_);
            trackedDeg_ = solved.pitchDeg, reaches_ = solved.reaches;
            return;
        }
    }
    reaches_ = true;
    trackedDeg_ = glm::degrees(std::atan2(to.y, std::max(glm::dot(to, flat), 0.05f))); // straight at it
}

void GunController::update(Scene& scene, float dt, const glm::vec3* aim, bool canFire) {
    Input& in = input();
    const PlayerInput* intent = localIntent(scene); // the player's commands (game_keys.h)
    // The source's keys (project.godot): slot_1..3 on 1..3 (4..8 unbound), next/prev_weapon on = and -.
    for (int i = 0; i < 3; ++i)
        if (in.pressed(static_cast<Key>(static_cast<int>(Key::Num1) + i))) select(i + 1);
    std::vector<int> held; // the occupied slots, in order
    for (int s = 1; s <= std::max(8, static_cast<int>(loadout_.size())); ++s)
        if (inSlot(s)) held.push_back(s);
    if (!held.empty()) {
        const auto at = std::find(held.begin(), held.end(), slot_);
        const int index = at == held.end() ? 0 : static_cast<int>(at - held.begin()), n = static_cast<int>(held.size());
        if (intent && intent->hit(moveActions().nextGun)) select(held[static_cast<std::size_t>((index + 1) % n)]);
        if (intent && intent->hit(moveActions().prevGun)) select(held[static_cast<std::size_t>((index + n - 1) % n)]);
        // The wheel cycles them too (down: next). The zoom is on T and G (camera/zoom_keys.h).
        if (const float wheel = in.mouseWheel(); wheel != 0.0f) select(held[static_cast<std::size_t>((index + (wheel < 0.0f ? 1 : n - 1)) % n)]);
    }
    const GunSpec* gun = active();
    const GunAim& aimRow = gunAim(gun ? gun->id : std::string());
    recoilDeg_ = std::max(0.0f, recoilDeg_ - aimRow.recoilRecover * dt); // always easing back, against each shot's kick
    track(scene); // the arm's angle toward the cursor's point on the level
    if (Torso* torso = scene.registry.get<Torso>(scene.playerEntity)) torso->pitch = (kGunPitchLevels - 1) - pitch(); // column 0: the arm highest

    cooldown_ = std::max(0.0f, cooldown_ - dt);
    if (!gun || !canFire || !intent || !intent->holding(moveActions().shoot) || cooldown_ > 0.0f) return;
    if (fire(scene, scene.playerEntity, *gun, ground_ ? &*ground_ : aim, pitchDegrees())) {
        cooldown_ = gun->interval, ++shots_;
        recoilDeg_ = std::min(recoilDeg_ + aimRow.recoil, aimRow.recoilMax); // the kick, felt by the next shot
    }
}

void GunController::updateAgents(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    const PlayerAction shoot = moveActions().shoot;
    reg.each<GunHand, Intent>([&](EntityId e, GunHand& h, Intent& in) {
        const GunSpec* gun = bySlot(h.slot);
        const float pitch = kPitchDegrees[static_cast<std::size_t>(std::clamp(h.pitch, 0, kGunPitchLevels - 1))];
        poseHeldGun(scene, e, h.held, gun, pitch);
        if (Torso* torso = reg.get<Torso>(e)) torso->pitch = (kGunPitchLevels - 1) - h.pitch;
        h.cooldown = std::max(0.0f, h.cooldown - dt);
        if (!gun || !in.holding(shoot) || h.cooldown > 0.0f) return;
        const glm::vec3 aim = in.aim;
        if (fire(scene, e, *gun, in.hasAim ? &aim : nullptr, pitch)) h.cooldown = gun->interval;
    });
}


std::optional<ShotPlan> GunController::plan(const Scene& scene, const glm::vec3* aim) const {
    const GunSpec* gun = active();
    return gun ? shotFrom(scene, scene.playerEntity, *gun, ground_ ? &*ground_ : aim, pitchDegrees()) : std::nullopt;
}

bool GunController::fire(Scene& scene, EntityId shooter, const GunSpec& gun, const glm::vec3* aim, float pitchDeg) {
    const FireMode* mode = findFireMode(gun.fire);
    if (!mode || !particles_) return false;
    const auto planned = shotFrom(scene, shooter, gun, aim, pitchDeg);
    if (!planned) return false;
    const cb::Team* team = scene.registry.get<cb::Team>(shooter);
    Shot shot{scene, gun, shooter, team ? team->id : cb::kNoTeam, planned->muzzle, planned->dir, planned->aim, *particles_};
    // _try_consume_ammo: a gun with an ammo type takes one from the shooter's inventory (none: free).
    if (Inventory* inv = scene.registry.get<Inventory>(shooter); inv && !gun.ammo.empty() && !inv->consume(gun.ammo, 1)) return false;
    if (!(*mode)(shot)) return false;
    playGunSound(scene, shooter, gun); // GunshotAudio.play() on every shot
    return true;
}

EntityId GunController::fireFromPlayer(Scene& scene, const std::string& projectile, const glm::vec3* target) {
    const Transform* t = scene.registry.get<Transform>(scene.playerEntity);
    if (!t || !cb::findProjectile(projectile)) return kNoEntity;
    const auto dir = flatAim(scene, *t, target);
    if (!dir) return kNoEntity;
    const cb::Team* team = scene.registry.get<cb::Team>(scene.playerEntity);
    const glm::vec3 muzzle = t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + *dir * 0.3f;
    return cb::fire(scene, projectile, muzzle, *dir, scene.playerEntity, team ? team->id : cb::kNoTeam);
}

} // namespace squadfare
