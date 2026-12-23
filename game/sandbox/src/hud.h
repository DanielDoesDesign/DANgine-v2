#pragma once
// Sandbox HUD: crosshair, movement status and a BBS-style message log (lines type out,
// then fade). Drawn with the engine's 2D overlay, so it pixelates with the game.
#include <dangine/dangine.h>

#include <deque>
#include <string>

class Player;

class Hud {
public:
    void message(std::string text);
    void setTitle(std::string title) { title_ = std::move(title); }
    void fadeIn(double seconds) { fadeUntil_ = now_ + seconds; fadeLength_ = seconds; } // from black
    // Watches the player for events worth a log line (jumps, landings, arrivals, mode changes).
    void observe(const Player& player, double time);
    void draw(dangine::Renderer& r, const Player& player, double time, float hp, bool hurt);

private:
    struct Line {
        std::string text;
        double time = -1.0; // when it was added; set on the next observe/draw
    };
    std::deque<Line> lines_;
    double now_ = 0.0;
    std::string title_ = "DANGINE // SANDBOX";
    double fadeUntil_ = 0.0, fadeLength_ = 1.0;

    bool wasOnGround_ = true;
    bool wasNoclip_ = false;
    int lastGoal_ = 0;
    float peakFallSpeed_ = 0.0f;
};
