#pragma once
// The match (TowerD): on a level with both Commands, pre-game (Enter starts), a 5 s countdown, then
// running (the spawners let out their waves) until a Command falls: the enemy's wins, the player's
// loses. After it, R plays the level again. Levels without both Commands are free play (no match,
// spawners always on).
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/vec2.hpp>

namespace squadfare {

enum class MatchState { Free, PreGame, Countdown, Running, Won, Lost };

class Match {
public:
    // Console sf_match; watches sf_match (the state, 0..5 as above) and sf_match_time.
    void init(dangine::Scene& scene);
    // The fixed tick, first: Enter starts, the countdown, a fallen Command ends it. True when R
    // reloaded the level (the rest of the tick should wait for the next).
    bool update(float dt);
    // The waves run: free play, or a running match.
    bool spawnersOn() const { return state_ == MatchState::Free || state_ == MatchState::Running; }
    // The state, the time and both Commands' health, on the screen layer (`canvas`: its size).
    void drawHud(dangine::Renderer& r, glm::vec2 canvas) const;
    MatchState state() const { return state_; }

private:
    void decide(); // after a load: a match when both Commands stand
    bool restart();

    dangine::Scene* scene_ = nullptr;
    MatchState state_ = MatchState::Free;
    bool decided_ = false; // the state was set for this level
    float timer_ = 0.0f;   // countdown left, or the match's running time
};

} // namespace squadfare
