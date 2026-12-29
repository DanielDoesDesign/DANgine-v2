#include "ui/screens/level_select.h"

#include "common/team.h"

#include <dangine/draw.h>
#include <dangine/input.h>

#include <array>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
struct TeamChoice {
    const char* name;
    int id;
};
constexpr std::array<TeamChoice, 2> kTeams{{{"BLUE", kPlayerTeam}, {"RED", kEnemyTeam}}};
constexpr int kRows = 3; // game type, map, team; then PLAY
const glm::vec4 kLabel(0.7f, 0.75f, 0.85f, 1.0f), kText(0.95f, 0.95f, 0.95f, 1.0f), kTitle(1.0f, 0.86f, 0.35f, 1.0f);

int wrapIndex(int i, int n) { return n > 0 ? (i % n + n) % n : 0; }
} // namespace

void LevelSelect::open() {
    all_ = scanLevels();
    filter();
}

void LevelSelect::filter() {
    shown_.clear();
    const char* mode = gameTypes()[type_].mode;
    for (int i = 0; i < static_cast<int>(all_.size()); ++i)
        if (all_[i].supports(mode)) shown_.push_back(i);
    map_ = 0; // "Select first if available"
}

const LevelEntry* LevelSelect::level() const {
    return shown_.empty() ? nullptr : &all_[shown_[map_]];
}

const GameType& LevelSelect::gameType() const { return gameTypes()[type_]; }

int LevelSelect::team() const { return kTeams[team_].id; }

LevelSelect::Choice LevelSelect::draw(const Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p) {
    Input& in = input();
    draw::screenRect(r, 0.0f, 0.0f, canvas.x, canvas.y, {0.02f, 0.02f, 0.04f, 0.6f});
    const float cx = canvas.x * 0.5f;
    constexpr float panelW = 300.0f, rowH = 18.0f, labelW = 80.0f;
    const float left = cx - panelW * 0.5f, field = left + labelW, fieldW = panelW - labelW;
    float y = canvas.y * 0.14f;
    screenTextCentred(r, cx, y, "SELECT MAP", kTitle);
    y += 24.0f;

    if (in.pressed(Key::Down)) focus_ = wrapIndex(focus_ + 1, kRows + 1);
    if (in.pressed(Key::Up)) focus_ = wrapIndex(focus_ - 1, kRows + 1);
    const int keyStep = in.pressed(Key::Right) ? 1 : in.pressed(Key::Left) ? -1 : 0;
    const auto row = [&](int index, const char* label, const std::string& value) {
        draw::screenText(r, left, y + 4.0f, label, kLabel);
        int step = screenSelector(r, p, field, y, fieldW, rowH, value, focus_ == index);
        if (step != 0) focus_ = index;
        if (step == 0 && focus_ == index) step = keyStep;
        y += rowH + 6.0f;
        return step;
    };

    const int types = static_cast<int>(gameTypes().size());
    if (const int s = row(0, "Game type", gameType().name)) type_ = wrapIndex(type_ + s, types), filter();
    const LevelEntry* pick = level();
    if (const int s = row(1, "Map", pick ? pick->meta.title : std::string("(none for this type)")); s && !shown_.empty())
        map_ = wrapIndex(map_ + s, static_cast<int>(shown_.size()));
    if (const int s = row(2, "Team", kTeams[team_].name)) team_ = wrapIndex(team_ + s, static_cast<int>(kTeams.size()));

    // The map's card: name and description (the source's launch count is not kept yet).
    pick = level();
    y += 4.0f;
    draw::screenRect(r, left, y, panelW, 70.0f, {0.06f, 0.07f, 0.1f, 0.85f});
    draw::screenFrame(r, left, y, panelW, 70.0f, {0.35f, 0.4f, 0.5f, 1.0f});
    if (pick) {
        draw::screenText(r, left + 6.0f, y + 6.0f, pick->meta.title, kTitle);
        float ty = y + 20.0f;
        for (const std::string& line : wrapText(pick->meta.description, static_cast<int>((panelW - 12.0f) / 6.0f))) {
            if (ty > y + 60.0f) break;
            draw::screenText(r, left + 6.0f, ty, line, kText);
            ty += 12.0f;
        }
    }
    y += 80.0f;

    constexpr float bw = 90.0f, bh = 20.0f;
    Choice chosen = Choice::None;
    if (screenButton(r, p, left, y, bw, bh, "BACK")) chosen = Choice::Back;
    if (screenButton(r, p, left + panelW - bw, y, bw, bh, "PLAY", focus_ == kRows) && pick) chosen = Choice::Play;
    if (chosen == Choice::None && in.pressed(Key::Return) && pick) chosen = Choice::Play;
    return chosen;
}

} // namespace squadfare
