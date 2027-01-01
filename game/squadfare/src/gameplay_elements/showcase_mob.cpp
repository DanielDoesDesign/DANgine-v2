#include "gameplay_elements/showcase_mob.h"

#include "agents/agent_factory.h"
#include "agents/archetypes.h"
#include "agents/movement/move_actions.h"
#include "agents/weapon/melee_attack.h"
#include "common/team.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/log.h>
#include <dangine/prefabs.h>
#include <dangine/scene.h>
#include <dangine/sleep.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <cstdlib>
#include <span>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::string_view kKind = "showcase_mob";
constexpr float kPhaseSeconds = 5.0f;

const ParamSpec kParams[] = {
    {"archetype", ParamKind::Choice, "zombie_grunt", "the mob on display (a mob archetype id)", "mob_archetypes"},
    {"team", ParamKind::Text, "1", "its side: 1 the player's (turrets leave it be), 2 enemies"},
};

// Where each mob stands: its marker's feet.
struct ShowcasePin {
    glm::vec3 at{0.0f};
};
} // namespace

void registerShowcaseBrain() {
    // Phases of kPhaseSeconds: stand, walk (the next of the eight directions each time), attack.
    registerBrain("showcase", [](Agent& a, Brain& b, float) {
        Intent& in = a.intent();
        in = Intent{};
        if (b.state.empty() || b.stateTime >= kPhaseSeconds) {
            const std::string next = b.state == "stand" ? "walk" : b.state == "walk" ? "attack" : "stand";
            if (next == "walk") b.board.goal.x += 1.0f; // the next direction
            setBrainState(b, next);
        }
        const float angle = b.board.goal.x * 0.7853982f; // 45 degrees a step
        const glm::vec2 dir(std::cos(angle), std::sin(angle));
        if (b.state == "walk") in.move = moveFromWorld(dir);
        if (b.state == "attack") {
            const glm::vec3 at = a.transform().position;
            in.aim = at + glm::vec3(dir.x, 0.0f, dir.y); // facing the last way it walked
            in.hasAim = true;
            in.setAction(moveActions().melee, true, true);
        }
    });
}

void registerShowcaseMobs(Scene& scene) {
    PrefabRegistry& p = scene.prefabs;
    registerParamChoices("mob_archetypes", [] {
        std::vector<std::string> ids;
        for (const MobArchetype& m : mobArchetypes()) ids.push_back(m.id);
        return ids;
    });
    Scene* s = &scene;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>{};
        all.push_back(kKind);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kKind) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        Registry& reg = s->registry;
        const EntityId e = reg.create();
        reg.add<Name>(e, {std::string(kind)});
        reg.add<Transform>(e, {.position = at, .yawDeg = yawDeg});
        reg.add<ShowcaseMob>(e, {.archetype = kParams[0].fallback});
        return e;
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kKind) return std::string_view("Showcase");
        return prev ? prev(kind) : std::string_view();
    };
    p.params = [prev = std::move(p.params)](std::string_view kind) -> std::span<const ParamSpec> {
        if (kind == kKind) return kParams;
        return prev ? prev(kind) : std::span<const ParamSpec>();
    };
    scene.levelHooks.entityParams = [prev = std::move(scene.levelHooks.entityParams)](Scene& sc, EntityId e, const nlohmann::json& entry, int index) {
        if (prev) prev(sc, e, entry, index);
        ShowcaseMob* m = sc.registry.get<ShowcaseMob>(e);
        if (!m) return;
        m->archetype = entry.value("archetype", std::string(kParams[0].fallback));
        const nlohmann::json& team = entry.contains("team") ? entry["team"] : nlohmann::json();
        m->team = team.is_number_integer() ? team.get<int>() : team.is_string() ? std::atoi(team.get<std::string>().c_str()) : kPlayerTeam;
        if (m->mob != kNoEntity && sc.registry.alive(m->mob)) // live from the editor: the mob made already changes side
            if (combat::Team* t = sc.registry.get<combat::Team>(m->mob)) t->id = m->team;
    };
}

void showcaseMobSystem(Scene& scene, Occupancy& occ) {
    Registry& reg = scene.registry;
    std::vector<std::pair<EntityId, glm::vec3>> fresh; // markers wanting a mob (made after the walk)
    reg.each<ShowcaseMob>([&](EntityId e, ShowcaseMob& m) {
        if (m.mob != kNoEntity && reg.alive(m.mob)) return;
        if (const Transform* t = reg.get<Transform>(e)) fresh.emplace_back(e, t->position);
    });
    for (const auto& [marker, at] : fresh) {
        ShowcaseMob& m = *reg.get<ShowcaseMob>(marker);
        const MobArchetype* arch = findMobArchetype(m.archetype);
        if (!arch) {
            log::warn("showcase_mob: no archetype '{}' in the mobs table", m.archetype);
            m.mob = marker; // tried: not again
            continue;
        }
        m.mob = spawnMob(scene, occ, *arch, {at.x, at.z}, {.stayAwake = true});
        if (m.mob == kNoEntity) continue;
        if (Brain* b = reg.get<Brain>(m.mob)) *b = Brain{.type = "showcase", .rng = b->rng};
        reg.remove<MeleeAttack>(m.mob); // it acts the swing, hitting nothing
        reg.add<ShowcasePin>(m.mob, {at});
        if (combat::Team* t = reg.get<combat::Team>(m.mob)) t->id = m.team; // spawnMob makes an enemy
        if (m.team != kEnemyTeam)
            if (Tint* tint = reg.get<Tint>(m.mob)) tint->color = glm::vec3(1.0f); // without an enemy's red cast
    }
    reg.each<ShowcasePin>([&](EntityId e, ShowcasePin& pin) { // walled in: back on its marker
        if (Transform* t = reg.get<Transform>(e)) t->position.x = pin.at.x, t->position.z = pin.at.z;
    });
}

} // namespace squadfare
