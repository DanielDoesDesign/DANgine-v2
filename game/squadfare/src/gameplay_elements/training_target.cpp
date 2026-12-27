#include "gameplay_elements/training_target.h"

#include "common/death_drop.h"
#include "common/ground.h"
#include "common/team.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/scene.h>
#include <dangine/sprites8/sprites8.h>

#include <algorithm>
#include <format>
#include <stdexcept>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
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

void TrainingTargets::init(Scene& scene) {
    scene_ = &scene;
    watch("sf_targets", [this] {
        return static_cast<double>(std::count_if(targets_.begin(), targets_.end(), [this](EntityId e) { return scene_->registry.has<cb::Health>(e); }));
    }, "training targets alive (sf_target)");
    const auto targetHp = [this](std::size_t i) { // a destroyed (killed) target reads 0; never spawned, -1
        if (i >= targets_.size()) return -1.0;
        const cb::Health* h = scene_->registry.get<cb::Health>(targets_[i]);
        return h ? static_cast<double>(h->value) : 0.0;
    };
    watch("sf_target_hp", [this, targetHp] { return targets_.empty() ? -1.0 : targetHp(targets_.size() - 1); }, "the last spawned target's health (0 once killed)");
    for (std::size_t i = 0; i < 4; ++i)
        watch(std::format("sf_target_hp_{}", i + 1), [targetHp, i] { return targetHp(i); }, "a target's health, by spawn order (0 killed, -1 none)");
    console().addCommand("sf_target", "sf_target <x> <z> [health=100] [team=2] [loot=basic_enemy]: a training target on the floor (loot '-' for none)",
                         [this](const Console::Args& a, std::string& out) {
                             float x = 0.0f, z = 0.0f, hp = 100.0f, team = kEnemyTeam;
                             if (a.size() < 3 || !number(a[1], x) || !number(a[2], z) || (a.size() > 3 && !number(a[3], hp)) || (a.size() > 4 && !number(a[4], team)))
                                 return void(out += "usage: sf_target <x> <z> [health] [team] [loot]\n");
                             const EntityId e = spawn(*scene_, x, z, static_cast<int>(hp), static_cast<int>(team), a.size() > 5 ? a[5] : "basic_enemy");
                             out += std::format("entity {}\n", e);
                         });
}

EntityId TrainingTargets::spawn(Scene& scene, float x, float z, int health, int team, const std::string& loot) {
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    const Transform* player = reg.get<Transform>(scene.playerEntity); // the floor at the player's level (not a roof above)
    const float y = player ? player->position.y : 0.0f;
    const glm::vec3 feet(x, groundBelow(scene, {x, y + 0.5f, z}), z);
    reg.add<Name>(e, {"target"});
    reg.add<Transform>(e, {.position = feet});
    reg.add<cb::Health>(e, {.value = health, .max = health});
    reg.add<cb::Hurtbox>(e, {}); // the source's agents: radius 0.1, height 0.4
    reg.add<cb::Team>(e, {.id = team});
    if (!loot.empty() && loot != "-") reg.add<LootDrop>(e, {loot});
    if (scene.renderer) {
        if (const sprites8::Sheet* sheet = sprites8::loadFirstSheet(
                *scene.renderer, {"assets_dev/sprites/male_adventurer.json", "assets/sprites/test/placeholder.json"})) {
            reg.add<sprites8::Sprite8>(e, {.sheet = sheet, .facingYaw = 3.14159265f});
            reg.add<SpriteVisual>(e, {.facing = SpriteFacing::Camera, .depthOffset = 0.3f});
        }
        reg.add<Tint>(e, {{1.0f, 0.55f, 0.55f}}); // an enemy's red cast
        reg.add<BlobShadow>(e, {.radius = 0.12f});
    }
    targets_.push_back(e);
    return e;
}

} // namespace squadfare
