#include "game_types/subject.h"

#include "agents/agent_factory.h"
#include "agents/archetypes.h"
#include "agents/movement/move_rules.h"
#include "agents/player_archetypes.h"
#include "common/team.h"
#include "camera/camera_rig.h"
#include "game_types/game_type.h"

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/ai/navigation.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/log.h>

#include <format>

namespace squadfare {

using namespace dangine;

namespace {

struct State {
    Occupancy* occ = nullptr;
    SpawnPlayerFn spawnPlayer;
    EntityId mob = kNoEntity; // the subject standing now (a mob, or the player's kit with no brain)
    bool pending = false;     // sf_subject asked for another since
};

State& st() {
    static State s;
    return s;
}

// The subject there now goes: the player unpossessed and removed, or the mob.
void clearSubject(Scene& scene) {
    State& s = st();
    if (Agent a = controlledAgent(scene); a.valid()) {
        const EntityId e = a.id();
        unpossess(scene);
        scene.registry.destroy(e); // its children too (the ears, the tracker)
    }
    if (s.mob != kNoEntity && scene.registry.alive(s.mob)) scene.registry.destroy(s.mob);
    s.mob = kNoEntity;
}

std::string subjectName() {
    const CVar* v = cvars().find("sf_subject");
    return v ? v->value : "player";
}

} // namespace

void registerSubject(Scene& scene, Occupancy& occ, SpawnPlayerFn spawnPlayer) {
    State& s = st();
    (void)scene;
    s.occ = &occ, s.spawnPlayer = std::move(spawnPlayer), s.mob = kNoEntity, s.pending = false;
    cvars().add("sf_subject", "player", "Squadfare: what stands in a tool level (game type none, the studio's Playground): player, a mob archetype (no brain), or nothing");
    console().addCommand("sf_subject", "sf_subject <player | archetype | nothing>: what stands in a tool level (game type none); swaps it in the running one",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += std::format("sf_subject = {}\n", subjectName()));
                             if (a[1] != "player" && a[1] != "nothing" && !findMobArchetype(a[1])) {
                                 out += "usage: sf_subject <player | nothing | archetype>; archetypes:";
                                 for (const MobArchetype& m : mobArchetypes()) out += " " + m.id;
                                 return void(out += "\n");
                             }
                             cvars().set("sf_subject", a[1]);
                             st().pending = true; // the running tool level swaps it next frame
                             out += std::format("subject: {}\n", a[1]);
                         });
}

void updateSubject(Scene& scene) {
    if (st().pending && currentGameType() == GameTypeId::None) spawnSubject(scene);
}

void spawnSubject(Scene& scene, bool newLevel) {
    State& s = st();
    s.pending = false;
    if (newLevel) s.mob = kNoEntity;
    clearSubject(scene);
    const std::string name = subjectName();
    const glm::vec3 at = backgroundFocus(scene);
    if (name == "player") { // an Advanced AI agent (the player's kit) with no brain, possessed by no one: input only from a script
        const PlayerArchetype* arch = findPlayerArchetype("");
        MoveRules rules;
        std::string error;
        if (!arch || !loadMoveRules("agent", rules, error)) return log::warn("squadfare: sf_subject player: {}", arch ? error : "no player archetype");
        s.mob = spawnAiAgent(scene, rules, *arch, kPlayerTeam, "player", at);
    } else {
        const MobArchetype* m = findMobArchetype(name);
        if (!m || !s.occ) return;
        s.mob = spawnMob(scene, *s.occ, *m, {at.x, at.z}, {.stayAwake = true});
        if (s.mob == kNoEntity) return log::warn("squadfare: sf_subject: no free cell for {} at ({:.1f}, {:.1f})", name, at.x, at.z);
    }
    Agent mob(scene, s.mob); // no brain: it stands, facing the way it started
    mob.controller().kind = "none";
    scene.registry.remove<Brain>(s.mob);
    scene.registry.remove<Navigation>(s.mob);
}

} // namespace squadfare
