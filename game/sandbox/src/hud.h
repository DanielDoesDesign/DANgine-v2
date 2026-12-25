#pragma once
// Sandbox HUD: crosshair, movement status and a centre-printed message log (lines type out,
// then fade). Drawn with the engine's 2D overlay, so it pixelates with the game.
#include <dangine/dangine.h>

#include <chrono>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace dangine { class Player; }

// The heads-up display: owns the message log and banner state; the game feeds it every update.
class Hud {
public:
    // Adds a log line (typed out, then faded).
    void message(std::string text);
    // The title line at the top.
    void setTitle(std::string title) { title_ = std::move(title); }
    // Set every update by the game (empty = none): a use prompt under the crosshair, a centred
    // panel (shop menu), and the carried weapon/items line under the health bar.
    void setPrompt(std::string text) { prompt_ = std::move(text); }
    void setPanel(std::vector<std::string> lines) { panel_ = std::move(lines); }
    // The player's level and the fraction of the way to the next (the XP bar).
    void setLevel(int level, float progress) { level_ = level; levelProgress_ = progress; }
    void setShowFps(bool on) { showFps_ = on; } // the frame rate, bottom right (sb_fps)
    void setCharge(float charge) { charge_ = charge; } // a charging attack, 0..1 (< 0: none): a bar under the crosshair
    void setLoadout(std::string weapon, std::string items) { weapon_ = std::move(weapon); items_ = std::move(items); }
    // Large centred title (entering a region): fades after a few seconds.
    void banner(std::string title, std::string subtitle) {
        bannerTitle_ = std::move(title);
        bannerSub_ = std::move(subtitle);
        bannerAt_ = now_;
    }
    // The loot popup: what a chest gave, as icons with their labels down the right edge; each
    // slides in, stays a few seconds and fades.
    void lootPopup(std::string item, int count, std::string label);
    // Where the popup's icons come from: a renderer texture per item (rows bottom-up, like a render
    // texture), 0 = none yet (the label still shows). Called while drawing.
    void setIconSource(std::function<dangine::TextureHandle(const std::string& item)> source) { iconFor_ = std::move(source); }
    int lootShown() const { return static_cast<int>(loot_.size()); } // entries still on screen (watch hud_loot)
    // Fades the screen in from black (level changes).
    void fadeIn(double seconds) { fadeUntil_ = now_ + seconds; fadeLength_ = seconds; } // from black
    // Watches the player for events worth a log line (jumps, landings, arrivals, mode changes).
    void observe(const dangine::Player& player, double time);
    // Draws everything over the frame; hp and hurt drive the health bar and the damage flash.
    void draw(dangine::Renderer& r, const dangine::Player& player, double time, float hp, bool hurt);

private:
    struct Line {
        std::string text;
        double time = -1.0; // when it was added; set on the next observe/draw
    };
    std::deque<Line> lines_;
    struct Loot {
        std::string item, label;
        int count = 1;
        double time = -1.0; // when it appears; set when first drawn (staggered)
    };
    std::deque<Loot> loot_;
    std::function<dangine::TextureHandle(const std::string&)> iconFor_;
    double now_ = 0.0;
    std::string title_ = "DANGINE // SANDBOX";
    std::string prompt_, weapon_, items_;
    int level_ = 0;
    float levelProgress_ = 0.0f;
    float charge_ = -1.0f;
    std::vector<std::string> panel_;
    std::string bannerTitle_, bannerSub_;
    double bannerAt_ = -100.0;
    double fadeUntil_ = 0.0, fadeLength_ = 1.0;

    bool wasOnGround_ = true;
    bool wasNoclip_ = false;
    int lastGoal_ = 0;
    float peakFallSpeed_ = 0.0f;

    // Frames per second, counted over real time (the game clock pauses) and shown twice a second.
    bool showFps_ = true;
    int fps_ = -1, fpsFrames_ = 0;
    std::chrono::steady_clock::time_point fpsSince_{}, fpsLast_{};
};
