#pragma once
// The match (CompGameType, every competitive mode; War is the only one so far): on a level with each
// side's Command and generator, pre-game until the countdown hits zero (the pre-game panel; READY or Enter
// starts the 5 s countdown; everyone frozen meanwhile: team_game.h), then running (the spawners let out
// their waves) until a Command falls (the enemy's wins, the player's loses) or the clock runs out
// (sf_match_length, 15 min: the Command with more health, in %, wins; equal is a draw). The post-game
// panel then; R plays the level again. Other levels are free play (no match, spawners always on).
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/vec2.hpp>

#include <algorithm>
#include <string>

namespace squadfare {

// A clock's text with split seconds: "mm:ss.cc" (the HUD's match clock, the post-game time).
std::string clockText(float seconds);

enum class MatchState { Free, PreGame, Countdown, Running, Won, Lost, Draw };

class Match {
public:
    // Console sf_match; watches sf_match (the state, 0..6 as above), sf_match_time, sf_match_left.
    void init(dangine::Scene& scene);
    // The fixed tick, first: Enter starts, the countdown, a fallen Command ends it. True when R
    // reloaded the level (the rest of the tick should wait for the next).
    bool update(float dt);
    // The waves run: free play, or a running match.
    bool spawnersOn() const { return state_ == MatchState::Free || state_ == MatchState::Running; }
    // The state, the time and both Commands' health, on the screen layer (`canvas`: its size).
    MatchState state() const { return state_; }
    float countdown() const { return state_ == MatchState::Countdown ? timer_ : 0.0f; } // seconds left
    // In pre-game: before the countdown hits zero (the pre-game panel, then the countdown; frozen).
    bool preGame() const { return state_ == MatchState::PreGame || state_ == MatchState::Countdown; }
    // Over: won, lost or drawn (the post-game panel; the game holds still).
    bool over() const { return state_ == MatchState::Won || state_ == MatchState::Lost || state_ == MatchState::Draw; }
    // The match's length (sf_match_length) and what is left of it: the HUD's clock, counting down.
    float length() const;
    float left() const { return std::max(0.0f, length() - time()); }
    // player_ready (the pre-game panel's READY): pre-game to the countdown.
    void ready();
    // SceneRouter.reload_current (PLAY AGAIN): the level again. True when it loaded.
    bool restart();
    float time() const { return state_ == MatchState::Running || over() ? timer_ : 0.0f; } // time_elapsed

private:
    void decide(); // after a load: a match when both Commands stand

    dangine::Scene* scene_ = nullptr;
    MatchState state_ = MatchState::Free;
    bool decided_ = false; // the state was set for this level
    float timer_ = 0.0f;   // countdown left, or the match's running time
};

} // namespace squadfare
