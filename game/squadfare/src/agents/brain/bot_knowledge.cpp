#include "agents/brain/bot_knowledge.h"

#include "agents/brain/bot_tuning.h"

#include "buildings/building.h"
#include "items/inventory.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/math.h>

#include <format>
#include <limits>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
bool alive(const Registry& reg, EntityId e) {
    const cb::Health* h = reg.get<cb::Health>(e);
    return reg.alive(e) && (!h || !h->dead);
}

// Something that fights: an agent (a character body) or a mob (a brain), not a building.
bool fighter(const Registry& reg, EntityId e) {
    return !reg.has<Building>(e) && (reg.has<AgentBody>(e) || reg.has<Brain>(e));
}

std::string nameOf(const Registry& reg, EntityId e) {
    if (e == kNoEntity) return "-";
    const Name* n = reg.get<Name>(e);
    if (n && !n->kind.empty()) return std::format("{} ({})", n->kind, e);
    if (const Building* b = reg.get<Building>(e)) return std::format("{} ({})", b->kind, e);
    return std::to_string(e);
}
} // namespace

bool BotKnowledge::claimed(const std::string& job, EntityId target) const {
    for (const TeammateClaim& c : claims)
        if (c.claim.job == job && (target == kNoEntity || c.claim.target == target)) return true;
    return false;
}

BotKnowledge knowBot(Scene& scene, EntityId self) {
    Registry& reg = scene.registry;
    BotKnowledge k;
    k.self = self;
    if (const cb::Team* t = reg.get<cb::Team>(self)) k.team = t->id;
    if (const Transform* t = reg.get<Transform>(self)) k.at = t->position;
    if (const cb::Health* h = reg.get<cb::Health>(self); h && h->max > 0) k.health = static_cast<float>(h->value) / static_cast<float>(h->max);
    if (const Inventory* inv = reg.get<Inventory>(self)) k.coins = inv->get("coin");
    if (const Hurt* h = reg.get<Hurt>(self); h && h->age <= botTuning().hurtMemory) {
        k.hurt = true;
        const cb::Team* by = h->by != kNoEntity ? reg.get<cb::Team>(h->by) : nullptr;
        if (h->by != self && by && cb::isEnemy(k.team, by->id) && alive(reg, h->by)) k.attacker = h->by; // not its own splash, not a teammate's
    }

    k.assets = teamAssets(scene, k.team);
    k.command = findBuilding(scene, "command", k.team);
    const Transform* cmd = k.command != kNoEntity ? reg.get<Transform>(k.command) : nullptr;
    k.base = cmd ? cmd->position : k.at;

    // The team's standing buildings, for the threats to them.
    std::vector<std::pair<EntityId, glm::vec3>> buildings;
    for (const auto& [kind, ids] : k.assets.standing)
        for (EntityId b : ids)
            if (const Transform* t = reg.get<Transform>(b)) buildings.emplace_back(b, t->position);

    float nearest = botTuning().sightRange, bestThreat = botTuning().baseGuard;
    reg.each<cb::Team, Transform>([&](EntityId e, cb::Team& t, Transform& tr) {
        if (e == self || !cb::isEnemy(k.team, t.id) || !fighter(reg, e) || !alive(reg, e)) return;
        if (const float d = math::flatLength(tr.position - k.at); d <= nearest) nearest = d, k.nearestEnemy = e;
        for (const auto& [b, at] : buildings)
            if (const float d = math::flatLength(tr.position - at); d <= bestThreat) bestThreat = d, k.baseThreat = e, k.threatened = b;
    });
    if (k.nearestEnemy != kNoEntity) k.nearestEnemyDist = nearest;

    // Gem deposits and the extractors standing on them (any team's).
    std::vector<glm::vec3> extractors;
    reg.each<Building, Transform>([&](EntityId e, Building& b, Transform& t) {
        if (b.kind == "gem_extractor" && alive(reg, e)) extractors.push_back(t.position);
    });
    float onIt = 2.0f; // the extractor's near_range (buildings.csv)
    for (const BuildingKind& bk : buildingKinds())
        if (bk.name == "gem_extractor") onIt = bk.nearRange;
    float bestDeposit = std::numeric_limits<float>::max();
    reg.each<Building, Transform>([&](EntityId e, Building& b, Transform& t) {
        if (b.kind != "gem_deposit") return;
        for (const glm::vec3& x : extractors)
            if (math::flatLength(x - t.position) <= onIt) return;
        if (const float d = math::flatLength(t.position - k.base); d < bestDeposit) bestDeposit = d, k.freeDeposit = e;
    });

    float nearestHurt = botTuning().sightRange;
    reg.each<AgentBody, cb::Team, cb::Health, Transform>([&](EntityId e, AgentBody&, cb::Team& t, cb::Health& h, Transform& tr) {
        if (e == self || t.id != k.team || h.dead || h.max <= 0 || static_cast<float>(h.value) >= botTuning().hurtTeammate * static_cast<float>(h.max)) return;
        if (const float d = math::flatLength(tr.position - k.at); d <= nearestHurt) nearestHurt = d, k.hurtTeammate = e;
    });

    reg.each<BotClaim, cb::Team>([&](EntityId e, BotClaim& c, cb::Team& t) {
        if (e != self && t.id == k.team && !c.job.empty() && alive(reg, e)) k.claims.push_back({e, c});
    });
    return k;
}

void registerBotKnowledge(Scene& scene) {
    cb::onHit([](Scene& s, const cb::Hit& h) {
        if (!s.registry.has<Brain>(h.target) || h.dealt <= 0) return;
        if (!s.registry.has<Hurt>(h.target)) s.registry.add<Hurt>(h.target, {});
        *s.registry.get<Hurt>(h.target) = Hurt{.age = 0.0f, .by = h.source};
    });
    Scene* sc = &scene;
    console().addCommand("sf_bot", "sf_bot <agent>: what that bot knows (itself, its base, its team, its teammates' claims; docs/design/AI.md)",
                         [sc](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += "usage: sf_bot <agent>\n");
                             const EntityId e = static_cast<EntityId>(std::stoul(a[1]));
                             const Registry& reg = sc->registry;
                             if (!reg.has<Brain>(e)) return void(out += "no brain on that entity\n");
                             const BotKnowledge k = knowBot(*sc, e);
                             const BotClaim* mine = reg.get<BotClaim>(e);
                             const Brain* b = reg.get<Brain>(e);
                             out += std::format("{}: team {}, health {:.0f}%, {} coins, decision '{}', claim '{}' {}\n", nameOf(reg, e), k.team, k.health * 100.0f, k.coins,
                                                b->decision, mine ? mine->job : "", mine ? nameOf(reg, mine->target) : "-");
                             if (b->board.hasGoal)
                                 out += std::format("  going to ({:.1f}, {:.1f}), {:.1f} m away\n", b->board.goal.x, b->board.goal.z, math::flatLength(b->board.goal - k.at));
                             out += std::format("  hurt {} by {}; nearest enemy {} at {:.1f} m\n", k.hurt ? "yes" : "no", nameOf(reg, k.attacker), nameOf(reg, k.nearestEnemy), k.nearestEnemyDist);
                             out += std::format("  hurt teammate {}\n", nameOf(reg, k.hurtTeammate));
                             out += std::format("  base: command {}, threat {} near {}, free deposit {}\n", nameOf(reg, k.command), nameOf(reg, k.baseThreat), nameOf(reg, k.threatened), nameOf(reg, k.freeDeposit));
                             std::string down, standing;
                             for (const auto& [kind, ids] : k.assets.down) down += std::format(" {}x{}", kind, ids.size());
                             for (const auto& [kind, ids] : k.assets.standing) standing += std::format(" {}x{}", kind, ids.size());
                             out += std::format("  team: {} gems, power {} / {}{}, {} damaged; standing{}; down{}\n", k.assets.gems, k.assets.power.used, k.assets.power.produced,
                                                k.assets.power.low() ? " (low)" : "", k.assets.damaged.size(), standing, down.empty() ? " none" : down);
                             for (const TeammateClaim& c : k.claims) out += std::format("  teammate {}: {} {}\n", nameOf(reg, c.who), c.claim.job, nameOf(reg, c.claim.target));
                         });
}

} // namespace squadfare
