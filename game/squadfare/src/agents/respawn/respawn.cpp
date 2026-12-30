#include "agents/respawn/respawn.h"

#include "agents/brain/ai_brain.h"
#include "game_types/game_type.h"
#include "game_types/spawn_points.h"

#include <dangine/agent.h>
#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/log.h>
#include <dangine/player.h>

#include <format>
#include <optional>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kHideAfter = 2.0f; // die(): the body hides after 2 s

// BaseGameType.respawn_agent: the game type's spawn point, or none (the agent stays where it is).
std::optional<glm::vec3> respawnPoint(Scene& scene, EntityId e) {
    if (currentGameType() == GameTypeId::War) return std::nullopt; // TeamGame overrides no get_spawn_point
    if (currentGameType() == GameTypeId::Ctf) // CTF (game_types/ctf.h): back at the team's spawn points
        if (const cb::Team* t = scene.registry.get<cb::Team>(e); t && t->id > 0)
            if (auto at = findSpawn(scene, std::format("spawn_team{}", t->id))) return at;
    if (auto at = findSpawn(scene, "spawn_freeroam")) return at;  // FreeRoamGameType.get_spawn_point
    return findSpawn(scene, "spawn_any");
}

void respawnMe(Scene& scene, EntityId e, AgentLife& life) {
    Registry& reg = scene.registry;
    life = {.livesLeft = life.livesLeft - 1};
    if (const auto at = respawnPoint(scene, e)) {
        if (e == scene.playerEntity && scene.player) scene.player->teleport(*at);
        else if (AgentBody* b = reg.get<AgentBody>(e); b && b->body) b->body->teleport(*at);
    }
    if (cb::Health* h = reg.get<cb::Health>(e)) h->value = h->max, h->dead = false; // health.restore()
    if (reg.has<Hidden>(e)) reg.remove<Hidden>(e);
    if (reg.has<Frozen>(e)) reg.remove<Frozen>(e);
    log::info("squadfare: {} respawned ({} lives left)", e == scene.playerEntity ? "the player" : "an agent", life.livesLeft);
}
} // namespace

void addRespawn(Scene& scene, EntityId e) {
    Registry& reg = scene.registry;
    if (!reg.has<Respawn>(e)) reg.add<Respawn>(e, {});
    if (!reg.has<AgentLife>(e)) reg.add<AgentLife>(e, {});
}

bool isDead(const Scene& scene, EntityId e) {
    const AgentLife* life = scene.registry.get<AgentLife>(e);
    return life && life->dead;
}

void registerRespawn(Scene& scene) {
    cb::onDeath([](Scene& s, const cb::Hit& h) { // die()
        Registry& reg = s.registry;
        AgentLife* life = reg.get<AgentLife>(h.target);
        Respawn* r = reg.get<Respawn>(h.target);
        if (!life || !r || life->dead) return;
        life->dead = true;
        life->deadTime = 0.0f;
        life->respawnAvailable = false;
        r->timer = r->respawnTime, r->timerActive = true; // respawn.start_timer()
        if (!reg.has<Frozen>(h.target)) reg.add<Frozen>(h.target); // no control while dead
        if (h.target == s.playerEntity) log::info("squadfare: the player died ({} lives left)", life->livesLeft);
    });
    Scene* s = &scene;
    watch("sf_player_dead", [s] { return isDead(*s, s->playerEntity) ? 1.0 : 0.0; }, "Squadfare: the player is dead (waiting to respawn)");
}

void respawnSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    reg.each<AgentLife, Respawn>([&](EntityId e, AgentLife& life, Respawn& r) {
        if (!life.dead) return;
        life.deadTime += dt;
        if (life.deadTime >= kHideAfter && !reg.has<Hidden>(e)) reg.add<Hidden>(e); // _on_death_hide
        if (!r.timerActive || (r.timer -= dt) > 0.0f) return;
        r.timerActive = false; // respawn_ready
        if (life.livesLeft == 0) return;
        if (e == scene.playerEntity) life.respawnAvailable = true; // the player clicks to come back
        else respawnMe(scene, e, life);
    });
}

bool manualRespawn(Scene& scene) {
    AgentLife* life = scene.registry.get<AgentLife>(scene.playerEntity);
    if (!life || !life->dead || !life->respawnAvailable) return false;
    respawnMe(scene, scene.playerEntity, *life);
    return true;
}

} // namespace squadfare
