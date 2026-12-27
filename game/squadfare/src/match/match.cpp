#include "match/match.h"

#include "game_types/game_type.h"
#include "buildings/building.h"
#include "common/team.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/levels.h>
#include <dangine/log.h>

#include <cmath>
#include <format>
#include <string>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kCountdown = 5.0f;

int commandHealth(const Scene& scene, int team) {
    const cb::Health* h = scene.registry.get<cb::Health>(findBuilding(scene, "command", team));
    return h ? h->value : 0;
}

void centred(Renderer& r, float canvasW, float y, const std::string& text, const glm::vec4& color) {
    const float x = std::floor((canvasW - textWidth(text)) * 0.5f);
    r.drawText(x + 1.0f, y + 1.0f, text, {0.0f, 0.0f, 0.0f, 1.0f});
    r.drawText(x, y, text, color);
}
} // namespace

void Match::init(Scene& scene) {
    scene_ = &scene;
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
    watch("sf_match", [this] { return static_cast<double>(state_); }, "Squadfare: the match (0 free play, 1 pre-game, 2 countdown, 3 running, 4 won, 5 lost)");
    watch("sf_match_time", [this] { return static_cast<double>(timer_); }, "Squadfare: countdown left, or the match's running time (s)");
}

void Match::decide() {
    if (decided_) return;
    decided_ = true;
    const bool both = findBuilding(*scene_, "command", kPlayerTeam) && findBuilding(*scene_, "command", kEnemyTeam);
    // War is TowerD (a match between the Commands); FreeRoam has none (game_types/game_type.h).
    state_ = currentGameType() == GameTypeId::War && both ? MatchState::PreGame : MatchState::Free;
    timer_ = 0.0f;
}

bool Match::restart() {
    const std::string level = scene_->world.name;
    log::info("squadfare: match restart ({})", level);
    return enterLevel(*scene_, level);
}

bool Match::update(float dt) {
    decide();
    Input& in = input();
    switch (state_) {
    case MatchState::Free:
        break;
    case MatchState::PreGame:
        if (in.pressed(Key::Return)) state_ = MatchState::Countdown, timer_ = kCountdown;
        break;
    case MatchState::Countdown:
        if ((timer_ -= dt) <= 0.0f) state_ = MatchState::Running, timer_ = 0.0f;
        break;
    case MatchState::Running:
        timer_ += dt;
        if (!findBuilding(*scene_, "command", kPlayerTeam)) state_ = MatchState::Lost;
        else if (!findBuilding(*scene_, "command", kEnemyTeam)) state_ = MatchState::Won;
        if (state_ != MatchState::Running) log::info("squadfare: match {} after {:.0f} s", state_ == MatchState::Won ? "won" : "lost", timer_);
        break;
    case MatchState::Won:
    case MatchState::Lost:
        if (in.pressed(Key::R)) return restart();
        break;
    }
    return false;
}

void Match::drawHud(Renderer& r, glm::vec2 canvas) const {
    if (state_ == MatchState::Free) return;
    const glm::vec4 white(1.0f), ally(0.55f, 0.75f, 1.0f, 1.0f), enemy(1.0f, 0.5f, 0.45f, 1.0f), gold(1.0f, 0.82f, 0.2f, 1.0f);
    const int secs = static_cast<int>(timer_);
    switch (state_) {
    case MatchState::PreGame: centred(r, canvas.x, 30.0f, "Press Enter to start", white); break;
    case MatchState::Countdown: centred(r, canvas.x, 30.0f, std::format("{}", static_cast<int>(std::ceil(timer_))), gold); break;
    case MatchState::Running: centred(r, canvas.x, 6.0f, std::format("{}:{:02}", secs / 60, secs % 60), white); break;
    case MatchState::Won: centred(r, canvas.x, 30.0f, "VICTORY  -  R to play again", gold); break;
    case MatchState::Lost: centred(r, canvas.x, 30.0f, "DEFEAT  -  R to play again", enemy); break;
    default: break;
    }
    r.drawText(6.0f, 30.0f, std::format("our command {}", commandHealth(*scene_, kPlayerTeam)), ally);
    r.drawText(6.0f, 40.0f, std::format("their command {}", commandHealth(*scene_, kEnemyTeam)), enemy);
}

} // namespace squadfare
