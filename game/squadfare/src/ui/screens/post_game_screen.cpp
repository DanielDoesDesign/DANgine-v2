#include "ui/screens/post_game_screen.h"

#include <dangine/draw.h>

#include <format>

namespace squadfare {

using namespace dangine;

PostGameScreen::Choice PostGameScreen::draw(const Canvas2D& r, glm::vec2 canvas, const Match& match) {
    if (match.state() != MatchState::Won && match.state() != MatchState::Lost) return Choice::None;
    const ScreenPointer p = screenPointer(r, canvas);
    const float cx = canvas.x * 0.5f, cy = canvas.y * 0.5f;
    draw::screenRect(r, 0.0f, 0.0f, canvas.x, canvas.y, {0.0f, 0.0f, 0.0f, 0.45f});
    const bool won = match.state() == MatchState::Won;
    screenTextCentred(r, cx, cy - 40.0f, won ? "VICTORY" : "DEFEAT", won ? glm::vec4(1.0f, 0.86f, 0.35f, 1.0f) : glm::vec4(1.0f, 0.5f, 0.45f, 1.0f));
    const int t = static_cast<int>(match.time());
    screenTextCentred(r, cx, cy - 24.0f, std::format("Time: {:02}:{:02}", t / 60, t % 60), {0.95f, 0.95f, 0.95f, 1.0f});
    constexpr float bw = 150.0f, bh = 18.0f;
    if (screenButton(r, p, cx - bw * 0.5f, cy - 4.0f, bw, bh, "RETURN TO OVERWORLD")) return Choice::Return;
    if (screenButton(r, p, cx - bw * 0.5f, cy + 20.0f, bw, bh, "PLAY AGAIN")) return Choice::PlayAgain;
    return Choice::None;
}

} // namespace squadfare
