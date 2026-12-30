#include "agents/brain/war_tree.h"

#include "agents/brain/bot_tuning.h"

#include "buildings/actions.h"
#include "buildings/building.h"
#include "buildings/power.h"
#include "common/team.h"

#include <dangine/ai/brain_trace.h>
#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/math.h>

#include <cmath>
#include <format>
#include <limits>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// The tree's context: the knowledge, plus the choices worked out before the walk (the tree only tests).
struct WarView {
    const BotKnowledge* k = nullptr;
    bool orders = false;
    bool heal = false; // its health wants healing (below heal health, or still healing and below healed health)
    EntityId fightTarget = kNoEntity;
    EntityId repairTarget = kNoEntity;
    EntityId healTeammate = kNoEntity;
    bool repairGenerator = false;
    glm::vec3 extractorSpot{0.0f}, turretSpot{0.0f};
    bool extractorOk = false, turretOk = false;
    bool income = false;   // an extractor standing and the power up: gems are coming in
    bool builtUp = false;  // the base has its turrets
};

// Room in the team's power for one more of `kind` (always, while power does not count).
bool powerFor(const BotKnowledge& k, std::string_view kind) {
    if (!powerActive()) return true;
    const int p = buildingPower(kind);
    return p >= 0 || k.assets.power.used - p <= k.assets.power.produced;
}

bool affordable(const BotKnowledge& k, std::string_view kind) { return k.assets.gems >= buildingCost(kind); }

// The first spot on rings around `centre` where the team could build `kind`; `toward` turns the rings'
// start (the enemy's side first).
bool findSpot(const Scene& scene, const Occupancy& occ, int team, std::string_view kind, const glm::vec3& centre, glm::vec2 toward,
              std::initializer_list<float> radii, glm::vec3& out) {
    const float start = glm::length(toward) > 1e-4f ? std::atan2(toward.y, toward.x) : 0.0f;
    constexpr int kSteps = 12;
    for (const float r : radii)
        for (int i = 0; i < kSteps; ++i) {
            // 0, +1, -1, +2, -2, ...: nearest the wanted side first.
            const int n = (i + 1) / 2 * (i % 2 ? 1 : -1);
            const float a = start + static_cast<float>(n) * (6.2831853f / kSteps);
            const glm::vec3 spot = buildSpot(occ, centre.x + std::cos(a) * r, centre.z + std::sin(a) * r);
            if (whyNotBuildAt(scene, occ, team, kind, spot).empty()) return out = spot, true;
        }
    return false;
}

// The tree, named "ai" (the brain type): the studio's Brain tab draws it, switches its branches off
// and reorders them (dangine/ai/brain_trace.h). Each test says what it checks, for the tab.
const DecisionTree<WarView>& warTree() {
    using T = DecisionTree<WarView>;
    static const T tree("ai", {
        T::branch("under attack", "hit by an enemy, or one in sight", [](const WarView& v) { return v.fightTarget != kNoEntity; }, {
            T::leaf("retreat", "health below retreat health, and a Command to go home to",
                    [](const WarView& v) { return v.k->health < botTuning().retreatHealth && v.k->command != kNoEntity; }),
            T::leaf("fight"),
        }),
        T::leaf("orders", "a task queued (sf_task)", [](const WarView& v) { return v.orders; }),
        T::leaf("heal", "health below heal health (or healing, below healed health)", [](const WarView& v) { return v.heal; }),
        T::leaf("defend", "an enemy near a team building", [](const WarView& v) { return v.k->baseThreat != kNoEntity; }),
        T::branch("base needs", {
            T::leaf("heal teammate", "a hurt teammate in sight, not claimed", [](const WarView& v) { return v.healTeammate != kNoEntity; }),
            T::leaf("repair generator", "a downed generator, not claimed", [](const WarView& v) { return v.repairGenerator; }),
            T::leaf("repair", "a wreck or a damaged building, not claimed", [](const WarView& v) { return v.repairTarget != kNoEntity; }),
        }),
        T::branch("build up", {
            T::leaf("extractor", "calm, a free deposit in base range, gems and power for it, a spot", [](const WarView& v) { return v.extractorOk; }),
            T::leaf("turret", "calm, fewer turrets than wanted, gems and power, a spot", [](const WarView& v) { return v.turretOk; }),
        }),
        T::leaf("save up", "the turrets not all built, and gems coming in", [](const WarView& v) { return !v.builtUp && v.income; }),
        T::leaf("push"),
    });
    return tree;
}

// What the bot knew, for the tracked agent's think record (the Brain tab's Knowledge).
void recordKnowledge(const Scene& scene, const BotKnowledge& k, const WarView& v) {
    const Registry& reg = scene.registry;
    const auto ent = [&](EntityId e) { return brainEntityText(reg, e); };
    recordField("health", std::format("{:.0f}%", k.health * 100.0f));
    recordField("coins", std::to_string(k.coins));
    recordField("hurt", k.hurt ? "yes, by " + ent(k.attacker) : "no");
    recordField("nearest enemy", k.nearestEnemy == kNoEntity ? "-" : std::format("{} at {:.1f} m", ent(k.nearestEnemy), k.nearestEnemyDist));
    recordField("command", ent(k.command));
    recordField("base threat", k.baseThreat == kNoEntity ? "-" : ent(k.baseThreat) + " near " + ent(k.threatened));
    recordField("free deposit", ent(k.freeDeposit));
    recordField("gems", std::to_string(k.assets.gems));
    recordField("power", std::format("{} / {}{}", k.assets.power.used, k.assets.power.produced, k.assets.power.low() ? " (low)" : ""));
    recordField("turrets", std::format("{} of {}", k.assets.count("turret"), botTuning().turrets));
    recordField("extractors", std::to_string(k.assets.count("gem_extractor")));
    recordField("hurt teammate", ent(k.hurtTeammate));
    std::string claims;
    for (const TeammateClaim& c : k.claims)
        if (!c.claim.job.empty()) claims += std::format("{}{}: {}", claims.empty() ? "" : "; ", ent(c.who), c.claim.job);
    recordField("teammates' claims", claims.empty() ? "-" : claims);
    recordField("fight target", ent(v.fightTarget));
    recordField("repair target", ent(v.repairTarget));
    recordField("orders", v.orders ? "yes" : "no");
}

glm::vec3 positionOf(const Scene& scene, EntityId e) {
    const Transform* t = scene.registry.get<Transform>(e);
    return t ? t->position : glm::vec3(0.0f);
}
} // namespace

BotGoal decideWar(Scene& scene, const Occupancy& occ, const BotKnowledge& k, bool orders, const BotGoal& was, Decision& decision) {
    const Registry& reg = scene.registry;
    WarView v{.k = &k, .orders = orders};
    const BotTuning& tune = botTuning();
    v.heal = k.health < tune.healHealth || (was.job == "heal" && k.health < tune.healedHealth);
    v.fightTarget = k.attacker != kNoEntity ? k.attacker : k.nearestEnemy;

    if (k.hurtTeammate != kNoEntity && !k.claimed("heal teammate", k.hurtTeammate)) v.healTeammate = k.hurtTeammate;
    if (was.job == "heal teammate") // the one it is healing: on to healed health while it stays in sight
        if (const cb::Health* h = reg.get<cb::Health>(was.target); h && !h->dead && h->max > 0 &&
            static_cast<float>(h->value) < tune.healedHealth * static_cast<float>(h->max) &&
            math::flatLength(positionOf(scene, was.target) - k.at) <= tune.sightRange)
            v.healTeammate = was.target;
    // Base needs: a downed generator first, then other wrecks, then the most damaged (unclaimed).
    if (const auto it = k.assets.down.find("generator"); it != k.assets.down.end())
        for (EntityId g : it->second)
            if (!k.claimed("repair", g)) {
                v.repairTarget = g, v.repairGenerator = true;
                break;
            }
    if (v.repairTarget == kNoEntity)
        for (const auto& [kind, ids] : k.assets.down)
            for (EntityId b : ids)
                if (v.repairTarget == kNoEntity && !k.claimed("repair", b)) v.repairTarget = b;
    if (v.repairTarget == kNoEntity) {
        float worst = 1.0f;
        for (EntityId b : k.assets.damaged)
            if (const cb::Health* h = reg.get<cb::Health>(b); h && h->max > 0 && !k.claimed("repair", b))
                if (const float f = static_cast<float>(h->value) / static_cast<float>(h->max); f < worst) worst = f, v.repairTarget = b;
    }

    // Build up: only when nothing more pressing (the spot search is the costly part).
    const EntityId enemyCommand = findBuilding(scene, "command", k.team == kPlayerTeam ? kEnemyTeam : kPlayerTeam);
    const glm::vec3 toEnemy3 = enemyCommand != kNoEntity ? positionOf(scene, enemyCommand) - k.base : glm::vec3(0.0f);
    const glm::vec2 toEnemy(toEnemy3.x, toEnemy3.z);
    const bool calm = v.fightTarget == kNoEntity && !orders && !v.heal && k.baseThreat == kNoEntity &&
                      v.repairTarget == kNoEntity && v.healTeammate == kNoEntity;
    if (calm && k.freeDeposit != kNoEntity && !k.claimed("build gem_extractor") && affordable(k, "gem_extractor") && powerFor(k, "gem_extractor")) {
        const glm::vec3 deposit = positionOf(scene, k.freeDeposit);
        if (math::flatLength(deposit - k.base) <= tune.baseRange)
            v.extractorOk = findSpot(scene, occ, k.team, "gem_extractor", deposit, k.base - deposit, {0.5f, 1.0f, 1.5f}, v.extractorSpot);
    }
    if (calm && !v.extractorOk && k.assets.count("turret") < tune.turrets && !k.claimed("build turret") && affordable(k, "turret") && powerFor(k, "turret"))
        v.turretOk = findSpot(scene, occ, k.team, "turret", k.base, toEnemy, {5.0f, 7.0f, 9.0f}, v.turretSpot);
    v.builtUp = k.assets.count("turret") >= tune.turrets;
    v.income = k.assets.count("gem_extractor") > 0 && !(powerActive() && k.assets.power.low());

    if (thinkRecording()) recordKnowledge(scene, k, v);
    decision = warTree().decide(v);
    const std::string& leaf = decision.leaf;
    BotGoal g{.job = leaf};
    if (leaf == "fight") g.target = v.fightTarget;
    else if (leaf == "retreat") g.target = k.command, g.point = k.base, g.hasPoint = true;
    else if (leaf == "heal") g.target = k.self, g.point = k.base, g.hasPoint = k.command != kNoEntity;
    else if (leaf == "heal teammate") g.target = v.healTeammate, g.point = positionOf(scene, v.healTeammate), g.hasPoint = true;
    else if (leaf == "defend") g.target = k.baseThreat, g.point = positionOf(scene, k.baseThreat), g.hasPoint = true;
    else if (leaf == "repair generator" || leaf == "repair") g.job = "repair", g.target = v.repairTarget, g.point = positionOf(scene, v.repairTarget), g.hasPoint = true;
    else if (leaf == "extractor") g.job = "build gem_extractor", g.kind = "gem_extractor", g.target = k.freeDeposit, g.point = v.extractorSpot, g.hasPoint = true;
    else if (leaf == "turret") g.job = "build turret", g.kind = "turret", g.point = v.turretSpot, g.hasPoint = true;
    else if (leaf == "save up") g.target = k.command, g.point = k.base, g.hasPoint = true;
    else if (leaf == "push") g.target = enemyCommand, g.point = positionOf(scene, enemyCommand), g.hasPoint = enemyCommand != kNoEntity;
    return g;
}

} // namespace squadfare
