#include "guns/gun_controller.h"

#include "agents/movement/move_actions.h"
#include "agents/visual/torso.h"
#include "guns/fire_modes.h"
#include "items/inventory.h"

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
} // namespace

void GunController::init(Scene& scene, particles::ParticleSystem& particles) {
    particles_ = &particles;
    registerProjectileLauncher();
    registerShotgun();
    registerLaserRifle();
    registerRepairGun();
    watch("sf_gun_slot", [this] { return slot_; }, "Squadfare: the gun in hand, its slot 1..8");
    watch("sf_gun_cooldown", [this] { return cooldown_; }, "Squadfare: seconds until the gun in hand fires again");
    watch("sf_gun_shots", [this] { return shots_; }, "Squadfare: shots the player has fired");
    watch("sf_gun_pitch", [this] { return pitch_; }, "Squadfare: the arm's pitch level 0..6 (3 flat, 6 the highest)");
    watch("sf_gun_pitch_deg", [this] { return pitchDegrees(); }, "Squadfare: the arm's pitch, degrees (+ up)");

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
    con.addCommand("sf_pitch", "sf_pitch [0..6]: the arm's pitch level (3 flat, 6 the highest: +30 degrees)", [this](const Console::Args& a, std::string& out) {
        float n = 0.0f;
        if (a.size() > 1 && number(a[1], n)) pitch_ = std::clamp(static_cast<int>(n), 0, kGunPitchLevels - 1);
        out += std::format("pitch {} ({:+.0f} degrees)\n", pitch_, pitchDegrees());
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

float GunController::pitchDegrees() const { return kPitchDegrees[static_cast<std::size_t>(std::clamp(pitch_, 0, kGunPitchLevels - 1))]; }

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
    }
    // pitch_up / pitch_down: the wheel (away: up). The zoom is on T and G (camera/zoom_keys.h).
    if (const float wheel = in.mouseWheel(); wheel != 0.0f)
        pitch_ = std::clamp(pitch_ + (wheel > 0.0f ? 1 : -1), 0, kGunPitchLevels - 1);
    if (Torso* torso = scene.registry.get<Torso>(scene.playerEntity)) torso->pitch = (kGunPitchLevels - 1) - pitch_; // column 0: the arm highest

    cooldown_ = std::max(0.0f, cooldown_ - dt);
    const GunSpec* gun = active();
    if (!gun || !canFire || !intent || !intent->holding(moveActions().shoot) || cooldown_ > 0.0f) return;
    if (fire(scene, scene.playerEntity, *gun, aim, pitchDegrees())) cooldown_ = gun->interval, ++shots_;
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

namespace {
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
} // namespace

std::optional<ShotPlan> GunController::plan(const Scene& scene, const glm::vec3* aim) const {
    const GunSpec* gun = active();
    return gun ? shotFrom(scene, scene.playerEntity, *gun, aim, pitchDegrees()) : std::nullopt;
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
    return (*mode)(shot);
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
