#include "match/match.h"
#include "common/logging.h"

#include "game_types/game_type.h"
#include "game_types/ctf.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "common/team.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/levels.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kCountdown = 5.0f;
CVar* gLength = nullptr; // sf_match_length

// A Command's health as a share of its max (0: gone): the clock's tie-break.
float commandShare(const Scene& scene, int team) {
    const cb::Health* h = scene.registry.get<cb::Health>(findBuilding(scene, "command", team));
    return h && h->max > 0 ? static_cast<float>(h->value) / static_cast<float>(h->max) : 0.0f;
}

void centred(const Canvas2D& r, float canvasW, float y, const std::string& text, const glm::vec4& color) {
    const float x = std::floor((canvasW - textWidth(text)) * 0.5f);
    r.drawText(x + 1.0f, y + 1.0f, text, {0.0f, 0.0f, 0.0f, 1.0f});
    r.drawText(x, y, text, color);
}
} // namespace

std::string clockText(float seconds) {
    const int cs = static_cast<int>(std::max(0.0f, seconds) * 100.0f); // hundredths
    return std::format("{:02}:{:02}.{:02}", cs / 6000, cs / 100 % 60, cs % 100);
}

float Match::length() const { return gLength ? std::max(1.0f, gLength->asFloat()) : 900.0f; }

void Match::init(Scene& scene) {
    scene_ = &scene;
    gLength = cvars().add("sf_match_length", "900", "Squadfare: a match's length in seconds (15 min); at zero the Command with more health wins, equal is a draw");
    scene.levelHooks.clearing = [this, prev = std::move(scene.levelHooks.clearing)](Scene& s) {
        if (prev) prev(s);
        decided_ = false;
        state_ = MatchState::Free;
    };
    console().addCommand("sf_match", "sf_match [new|start|go|restart]: the match: a new one if both Commands stand, start the countdown, run it now, or play the level again",
                         [this](const Console::Args& a, std::string& out) {
                             const std::string what = a.size() > 1 ? a[1] : "";
                             if (what == "new") decided_ = false; // look for the Commands again (built from the console)
                             decide();
                             if (state_ == MatchState::Free) return void(out += "free play (no match on this level)\n");
                             if (what == "start" && state_ == MatchState::PreGame) state_ = MatchState::Countdown, timer_ = kCountdown;
                             else if (what == "go") state_ = MatchState::Running, timer_ = 0.0f;
                             else if (what == "restart") restart();
                             out += std::format("match state {}\n", static_cast<int>(state_));
                         });
    watch("sf_match", [this] { return static_cast<double>(state_); }, "Squadfare: the match (0 free play, 1 pre-game, 2 countdown, 3 running, 4 won, 5 lost, 6 draw)");
    watch("sf_match_left", [this] { return static_cast<double>(left()); }, "Squadfare: the match's clock, counting down (s)");
    watch("sf_match_time", [this] { return static_cast<double>(timer_); }, "Squadfare: countdown left, or the match's running time (s)");
    addStatus("match", [this] { // status (devtools.h): the match, the gems, both Commands
        static constexpr const char* kStates[] = {"free play", "pre-game", "countdown", "running", "won", "lost", "draw"};
        nlohmann::json j{{"state", kStates[static_cast<int>(state_)]}, {"time", std::round(static_cast<double>(timer_) * 10.0) / 10.0},
                         {"gems", {{"player_team", teamGems(kPlayerTeam)}, {"enemy_team", teamGems(kEnemyTeam)}}}};
        if (!scene_) return j;
        for (const auto& [team, key] : {std::pair{kPlayerTeam, "player_command"}, std::pair{kEnemyTeam, "enemy_command"}}) {
            const EntityId c = findBuilding(*scene_, "command", team);
            const cb::Health* h = c ? scene_->registry.get<cb::Health>(c) : nullptr;
            j[key] = h ? nlohmann::json{{"entity", c}, {"health", h->value}, {"max", h->max}} : nlohmann::json(nullptr);
        }
        return j;
    });
}

void Match::decide() {
    if (decided_) return;
    decided_ = true;
    // War is valid only when each side has its Command and its generator (the base's power,
    // buildings/power.h; docs/design/ECONOMY.md); CTF when each side has a flag stand (ctf.h). FreeRoam
    // and Deathmatch have no match (game_types/game_type.h).
    const GameTypeId type = currentGameType();
    bool valid = false;
    if (type == GameTypeId::War) {
        valid = true;
        for (const int team : {kPlayerTeam, kEnemyTeam})
            for (const char* kind : {"command", "generator"})
                if (!findBuilding(*scene_, kind, team)) {
                    valid = false;
                    kMatchLog.warn("no war: team {} has no {} (free play)", team, kind);
                }
    } else if (type == GameTypeId::Ctf) {
        valid = ctfValid(*scene_);
        if (valid) ctfStart(*scene_);
        else kMatchLog.warn("no ctf: a side has no flag_stand (free play)");
    }
    state_ = valid ? MatchState::PreGame : MatchState::Free;
    timer_ = 0.0f;
}

bool Match::restart() {
    const std::string level = scene_->world.name;
    kMatchLog.info("match restart ({})", level);
    return enterLevel(*scene_, level);
}

void Match::ready() {
    if (state_ == MatchState::PreGame) state_ = MatchState::Countdown, timer_ = kCountdown;
}

bool Match::update(float dt) {
    decide();
    Input& in = input();
    switch (state_) {
    case MatchState::Free:
        break;
    case MatchState::PreGame:
        break; // the pre-game screen's READY calls ready()
        break;
    case MatchState::Countdown:
        if ((timer_ -= dt) <= 0.0f) state_ = MatchState::Running, timer_ = 0.0f;
        break;
    case MatchState::Running:
        timer_ = std::min(timer_ + dt, length());
        if (currentGameType() == GameTypeId::Ctf) { // captures: first to the target, or the most at the clock
            ctfSystem(*scene_, dt);
            const int ours = ctfScore(kPlayerTeam), theirs = ctfScore(kEnemyTeam);
            if (ours >= ctfCapturesToWin()) state_ = MatchState::Won;
            else if (theirs >= ctfCapturesToWin()) state_ = MatchState::Lost;
            else if (timer_ >= length()) state_ = ours > theirs ? MatchState::Won : ours < theirs ? MatchState::Lost : MatchState::Draw;
        } else if (!findBuilding(*scene_, "command", kPlayerTeam)) state_ = MatchState::Lost;
        else if (!findBuilding(*scene_, "command", kEnemyTeam)) state_ = MatchState::Won;
        else if (timer_ >= length()) { // time: the Command with more health (in %) wins
            const float ours = commandShare(*scene_, kPlayerTeam), theirs = commandShare(*scene_, kEnemyTeam);
            state_ = ours > theirs ? MatchState::Won : ours < theirs ? MatchState::Lost : MatchState::Draw;
        }
        if (state_ != MatchState::Running)
            kMatchLog.info("match {} after {:.0f} s", state_ == MatchState::Won ? "won" : state_ == MatchState::Lost ? "lost" : "drawn", timer_);
        break;
    case MatchState::Won:
    case MatchState::Lost:
    case MatchState::Draw:
        if (in.pressed(Key::R)) return restart();
        break;
    }
    return false;
}

} // namespace squadfare
