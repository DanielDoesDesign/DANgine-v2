#include "guns/gun_controller.h"

#include <dangine/combat/projectile.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/input.h>
#include <dangine/player.h>
#include <dangine/scene.h>

#include <cmath>
#include <format>
#include <stdexcept>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kMuzzleHeight = 0.2f; // shots fly at the agents' middle (hurtbox height 0.4)

bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}
} // namespace

void GunController::init(Scene& scene) {
    Scene* sc = &scene;
    Console& con = console();
    con.addCommand("sf_fire", "sf_fire [weapon] [x z]: fire a weapon (disc, grenade, bullet) from the player, towards (x, z) or along the view",
                   [this, sc](const Console::Args& a, std::string& out) {
                       const std::string weapon = a.size() > 1 ? a[1] : weapon_;
                       glm::vec3 target(0.0f);
                       const bool aimed = a.size() > 3 && number(a[2], target.x) && number(a[3], target.z);
                       const EntityId e = fireFromPlayer(*sc, weapon, aimed ? &target : nullptr);
                       out += e ? std::format("entity {}\n", e) : std::format("can't fire '{}' (cb_list)\n", weapon);
                   });
    con.addCommand("sf_weapon", "sf_weapon [name]: the weapon the left mouse button fires (disc, grenade, bullet)",
                   [this](const Console::Args& a, std::string& out) {
                       if (a.size() > 1) {
                           if (!cb::findProjectile(a[1])) return void(out += std::format("no weapon '{}' (cb_list)\n", a[1]));
                           weapon_ = a[1];
                       }
                       out += weapon_ + "\n";
                   });
}

void GunController::update(Scene& scene, const glm::vec3* aim, bool canFire) {
    if (canFire && input().pressed(Key::MouseLeft)) fireFromPlayer(scene, weapon_, aim);
}

EntityId GunController::fireFromPlayer(Scene& scene, const std::string& projectile, const glm::vec3* target) {
    const Transform* t = scene.registry.get<Transform>(scene.playerEntity);
    if (!t || !cb::findProjectile(projectile)) return kNoEntity;
    glm::vec3 dir;
    if (target) {
        dir = glm::vec3(target->x - t->position.x, 0.0f, target->z - t->position.z);
    } else if (scene.player) { // along the way the player faces, level
        const float yaw = scene.player->camera().yaw;
        dir = glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw));
    } else {
        return kNoEntity;
    }
    if (glm::length(dir) < 1e-4f) return kNoEntity;
    dir = glm::normalize(dir);
    const cb::Team* team = scene.registry.get<cb::Team>(scene.playerEntity);
    const glm::vec3 muzzle = t->position + glm::vec3(0.0f, kMuzzleHeight, 0.0f) + dir * 0.3f;
    return cb::fire(scene, projectile, muzzle, dir, scene.playerEntity, team ? team->id : cb::kNoTeam);
}

} // namespace squadfare
