#include "agents/brain/ai_brain.h"

#include "agents/movement/move_actions.h"

#include <dangine/ai/brain.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/math.h>
#include <dangine/scene.h>

#include <array>
#include <cmath>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// ai_brain.gd's exports and player_perception.tscn's sphere.
constexpr float kRoamInterval = 1.0f, kMoveSpeedRadius = 3.0f, kShootRange = 5.0f, kShootRangeTolerance = 1.0f;
constexpr float kDetectRadius = 20.0f;
constexpr std::array<glm::vec2, 9> kWanderDirs{{{0, 0}, {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}}};

// What the brain keeps between ticks beyond the Blackboard: the wander's move and aim.
struct AiBrainState {
    glm::vec2 move{0.0f};   // world (x, z)
    float aimAngle = 0.0f, aimDistance = 0.0f;
    float wanderTimer = 0.0f;
};

bool alive(Scene& scene, EntityId e) {
    const cb::Health* h = scene.registry.get<cb::Health>(e);
    return scene.registry.alive(e) && (!h || !h->dead);
}

// DetectOthers: the nearest living character-bodied agent of an enemy team within the sphere.
EntityId detect(Scene& scene, EntityId self, const glm::vec3& from, int team) {
    EntityId best = kNoEntity;
    float bestDist = kDetectRadius;
    scene.registry.each<AgentBody, cb::Team, Transform>([&](EntityId e, AgentBody&, cb::Team& t, Transform& tr) {
        if (e == self || !cb::isEnemy(team, t.id) || !alive(scene, e)) return;
        const float d = math::flatLength(tr.position - from);
        if (d <= bestDist) best = e, bestDist = d;
    });
    return best;
}

void setRandomWander(Brain& b, AiBrainState& s) {
    s.move = kWanderDirs[static_cast<std::size_t>(brainRandom(b) * kWanderDirs.size()) % kWanderDirs.size()];
    s.aimAngle = brainRandom(b) * 6.2831853f;
    s.aimDistance = 0.1f + brainRandom(b) * (kMoveSpeedRadius - 0.1f);
}
} // namespace

void registerAiBrain() {
    registerBrain("ai", [](Agent& a, Brain& b, float dt) {
        Intent& in = a.intent();
        in = Intent{};
        if (a.has<Frozen>()) return;
        Scene& scene = a.scene();
        if (!a.has<AiBrainState>()) {
            a.add<AiBrainState>({});
            setRandomWander(b, *a.get<AiBrainState>()); // setup: _set_random_wander
        }
        AiBrainState& s = *a.get<AiBrainState>();
        const glm::vec3 from = a.transform().position;
        const cb::Team* team = a.get<cb::Team>();

        // The perception: agro on the first enemy in the sphere; cleared when it leaves or dies.
        if (b.board.target != kNoEntity) {
            const Transform* t = scene.registry.get<Transform>(b.board.target);
            if (!t || !alive(scene, b.board.target) || math::flatLength(t->position - from) > kDetectRadius) {
                b.board.target = kNoEntity; // clear_agro: back to the queue (wander)
                setBrainState(b, "wander");
            }
        }
        if (b.board.target == kNoEntity) {
            if (const EntityId seen = detect(scene, a.id(), from, team ? team->id : cb::kNoTeam); seen != kNoEntity) {
                b.board.target = seen; // set_agro
                setBrainState(b, "agro");
            }
        }

        if (b.board.target != kNoEntity) { // _do_shoot_at
            const glm::vec3 target = scene.registry.get<Transform>(b.board.target)->position;
            const glm::vec2 to(target.x - from.x, target.z - from.z);
            const float dist = glm::length(to);
            s.move = std::abs(dist - kShootRange) > kShootRangeTolerance && dist > 1e-4f ? to / dist : glm::vec2(0.0f);
            in.aim = target;
            in.hasAim = true;
            in.setAction(moveActions().shoot, true, false);
        } else { // WANDER
            if (b.state.empty()) setBrainState(b, "wander");
            s.wanderTimer -= dt;
            if (s.wanderTimer <= 0.0f) {
                s.wanderTimer = kRoamInterval;
                setRandomWander(b, s);
            }
            in.aim = from + glm::vec3(std::cos(s.aimAngle), 0.0f, std::sin(s.aimAngle)) * s.aimDistance; // set_aim_polar
            in.hasAim = true;
        }
        in.move = s.move == glm::vec2(0.0f) ? glm::vec2(0.0f) : moveFromWorld(glm::normalize(s.move));
    });
}

} // namespace squadfare
