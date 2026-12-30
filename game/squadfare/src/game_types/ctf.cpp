#include "game_types/ctf.h"

#include "agents/respawn/respawn.h"
#include "common/logging.h"
#include "common/team.h"
#include "gameplay_elements/flag.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/math.h>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kTouch = 1.0f; // metres on the ground: an agent touches a flag, a carrier its stand
std::array<int, 3> gScore{};   // per team: 0 none, 1 allies, 2 enemies
CVar* gCaptures = nullptr;
CVar* gReturn = nullptr;

EntityId standOf(const Scene& scene, int team) {
    EntityId found = kNoEntity;
    const_cast<Registry&>(scene.registry).each<Name, cb::Team>([&](EntityId e, Name& n, cb::Team& t) {
        if (!found && n.kind == "flag_stand" && t.id == team) found = e;
    });
    return found;
}

glm::vec3 positionOf(const Scene& scene, EntityId e) {
    const Transform* t = scene.registry.get<Transform>(e);
    return t ? t->position : glm::vec3(0.0f);
}

void home(Scene& scene, EntityId flag, CtfFlag& f) {
    f.carrier = kNoEntity;
    f.droppedFor = -1.0f;
    if (Transform* t = scene.registry.get<Transform>(flag)) t->position = positionOf(scene, f.stand);
}

bool atHome(const CtfFlag& f) { return f.carrier == kNoEntity && f.droppedFor < 0.0f; }

// Agents that may touch flags: alive, on a side.
struct Toucher {
    EntityId e;
    int team;
    glm::vec3 at;
};
std::vector<Toucher> touchers(Scene& scene) {
    std::vector<Toucher> out;
    scene.registry.each<AgentLife, cb::Team, Transform>([&](EntityId e, AgentLife& life, cb::Team& t, Transform& tr) {
        const cb::Health* h = scene.registry.get<cb::Health>(e);
        if (life.dead || (h && h->dead) || t.id <= 0) return;
        out.push_back({e, t.id, tr.position});
    });
    return out;
}

bool carrying(const Scene& scene, EntityId agent) {
    bool any = false;
    const_cast<Registry&>(scene.registry).each<CtfFlag>([&](EntityId, CtfFlag& f) { any = any || f.carrier == agent; });
    return any;
}
} // namespace

int ctfScore(int team) { return team >= 0 && team < static_cast<int>(gScore.size()) ? gScore[team] : 0; }
int ctfCapturesToWin() { return gCaptures ? std::max(1, gCaptures->asInt()) : 3; }

bool ctfValid(const Scene& scene) { return standOf(scene, kPlayerTeam) != kNoEntity && standOf(scene, kEnemyTeam) != kNoEntity; }

void ctfStart(Scene& scene) {
    gScore = {};
    Registry& reg = scene.registry;
    for (const int team : {kPlayerTeam, kEnemyTeam}) {
        const EntityId stand = standOf(scene, team);
        EntityId flag = kNoEntity;
        reg.each<Name, cb::Team>([&](EntityId e, Name& n, cb::Team& t) {
            if (!flag && n.kind == "flag" && t.id == team) flag = e;
        });
        if (flag == kNoEntity && scene.prefabs.spawn) { // a side with no flag in the level gets one
            flag = scene.prefabs.spawn("flag", positionOf(scene, stand), 0.0f);
            setFlagTeam(scene, flag, team);
        }
        if (flag == kNoEntity) continue;
        if (!reg.has<CtfFlag>(flag)) reg.add<CtfFlag>(flag, {});
        CtfFlag& f = *reg.get<CtfFlag>(flag);
        f = {.team = team, .stand = stand};
        home(scene, flag, f);
    }
    kMatchLog.info("ctf: flags on their stands, {} captures to win", ctfCapturesToWin());
}

void ctfSystem(Scene& scene, float dt) {
    Registry& reg = scene.registry;
    const std::vector<Toucher> agents = touchers(scene);
    std::vector<EntityId> flags;
    reg.each<CtfFlag>([&](EntityId e, CtfFlag&) { flags.push_back(e); });
    for (const EntityId flag : flags) {
        CtfFlag& f = *reg.get<CtfFlag>(flag);
        Transform* ft = reg.get<Transform>(flag);
        if (!ft) continue;
        if (f.carrier != kNoEntity) { // carried: it follows its carrier, or drops where the carrier fell
            const AgentLife* life = reg.get<AgentLife>(f.carrier);
            const cb::Health* h = reg.get<cb::Health>(f.carrier);
            if (!reg.alive(f.carrier) || (life && life->dead) || (h && h->dead)) {
                kMatchLog.info("ctf: team {} flag dropped", f.team);
                f.carrier = kNoEntity;
                f.droppedFor = 0.0f;
                continue;
            }
            ft->position = positionOf(scene, f.carrier);
            // A capture: at the carrier's own stand, its own flag home.
            const int side = reg.get<cb::Team>(f.carrier)->id;
            const EntityId ownStand = standOf(scene, side);
            bool ownHome = false;
            reg.each<CtfFlag>([&](EntityId, CtfFlag& o) { ownHome = ownHome || (o.team == side && atHome(o)); });
            if (ownStand != kNoEntity && ownHome && math::flatDistance(ft->position, positionOf(scene, ownStand)) <= kTouch) {
                ++gScore[side];
                kMatchLog.info("ctf: team {} captured ({} - {})", side, gScore[kPlayerTeam], gScore[kEnemyTeam]);
                home(scene, flag, f);
            }
            continue;
        }
        if (f.droppedFor >= 0.0f && (f.droppedFor += dt) >= (gReturn ? gReturn->asFloat() : 15.0f)) { // left too long: home
            kMatchLog.info("ctf: team {} flag returned (time)", f.team);
            home(scene, flag, f);
            continue;
        }
        for (const Toucher& a : agents) {
            if (math::flatDistance(a.at, ft->position) > kTouch) continue;
            if (a.team != f.team && !carrying(scene, a.e)) { // an enemy takes it
                f.carrier = a.e;
                f.droppedFor = -1.0f;
                kMatchLog.info("ctf: team {} took team {}'s flag", a.team, f.team);
                break;
            }
            if (a.team == f.team && f.droppedFor >= 0.0f) { // a defender sends it home
                kMatchLog.info("ctf: team {} flag returned", f.team);
                home(scene, flag, f);
                break;
            }
        }
    }
}

void registerCtf(Scene& scene) {
    Scene* s = &scene;
    gCaptures = cvars().add("sf_ctf_captures", "3", "Squadfare CTF: captures to win");
    gReturn = cvars().add("sf_ctf_return", "15", "Squadfare CTF: seconds a dropped flag lies before it goes home");
    gScore = {};
    scene.levelHooks.clearing = [prev = std::move(scene.levelHooks.clearing)](Scene& sc) {
        if (prev) prev(sc);
        gScore = {};
    };
    console().addCommand("sf_ctf", "sf_ctf [score <team> <n>]: the CTF score, or set a team's",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() > 3 && a[1] == "score") gScore[std::clamp(std::stoi(a[2]), 0, 2)] = std::stoi(a[3]);
                             out += std::format("ctf {} - {} (to {})\n", gScore[kPlayerTeam], gScore[kEnemyTeam], ctfCapturesToWin());
                         });
    watch("sf_ctf_ours", [] { return static_cast<double>(gScore[kPlayerTeam]); }, "Squadfare CTF: the player's team's captures");
    watch("sf_ctf_theirs", [] { return static_cast<double>(gScore[kEnemyTeam]); }, "Squadfare CTF: the enemy's captures");
    watch("sf_ctf_carrying", [s] { return carrying(*s, s->playerEntity) ? 1.0 : 0.0; }, "Squadfare CTF: 1 while the player carries the enemy flag");
}

} // namespace squadfare
