#include "menu.h"

#include <dangine/settings.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>

using dangine::Key;

namespace {

const glm::vec4 kGold{0.95f, 0.75f, 0.35f, 1.0f};
const glm::vec4 kText{0.82f, 0.82f, 0.78f, 1.0f};
const glm::vec4 kDim{0.5f, 0.5f, 0.5f, 1.0f};
constexpr float kRow = 14.0f;

// 5x7 block letters for the title.
const char* glyph(char c) {
    switch (c) {
    case 'D': return "11110" "10001" "10001" "10001" "10001" "10001" "11110";
    case 'A': return "01110" "10001" "10001" "11111" "10001" "10001" "10001";
    case 'N': return "10001" "11001" "10101" "10011" "10001" "10001" "10001";
    case 'G': return "01111" "10000" "10000" "10111" "10001" "10001" "01111";
    case 'I': return "11111" "00100" "00100" "00100" "00100" "00100" "11111";
    case 'E': return "11111" "10000" "10000" "11110" "10000" "10000" "11111";
    case 'S': return "01111" "10000" "10000" "01110" "00001" "00001" "11110";
    case 'B': return "11110" "10001" "10001" "11110" "10001" "10001" "11110";
    case 'O': return "01110" "10001" "10001" "10001" "10001" "10001" "01110";
    case 'X': return "10001" "10001" "01010" "00100" "01010" "10001" "10001";
    default: return "00000" "00000" "00000" "00000" "00000" "00000" "00000";
    }
}

void blockTitle(dangine::Renderer& r, const std::string& text, float cx, float y, float px, double time) {
    const float w = static_cast<float>(text.size()) * 6.0f * px - px;
    float x = std::floor(cx - w / 2);
    for (std::size_t i = 0; i < text.size(); ++i) {
        const char* g = glyph(text[i]);
        const float wave = std::sin(static_cast<float>(time) * 2.0f + static_cast<float>(i) * 0.6f) * 0.08f;
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (g[row * 5 + col] != '1') continue;
                const float rx = x + col * px, ry = y + row * px;
                r.drawRect(rx + 2, ry + 2, px, px, {0.0f, 0.0f, 0.0f, 0.7f});
                const float shade = 1.0f - row * 0.06f + wave;
                r.drawRect(rx, ry, px, px, {kGold.r * shade, kGold.g * shade, kGold.b * shade, 1.0f});
            }
        }
        x += 6.0f * px;
    }
}

void shadowText(dangine::Renderer& r, float x, float y, const std::string& t, const glm::vec4& c) {
    r.drawText(x + 1, y + 1, t, {0, 0, 0, 0.8f});
    r.drawText(x, y, t, c);
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

void Menu::open(Screen screen, bool inGame) {
    screen_ = screen;
    inGame_ = inGame;
    selected_ = 0;
    group_.clear();
    capturing_ = false;
}

std::vector<std::string> Menu::mainItems() const {
    std::vector<std::string> items;
    if (inGame_) items.push_back("Continue");
    for (const char* s : {"New game", "The gallery", "Settings", "Debug", "Quit"}) items.emplace_back(s);
    return items;
}

void Menu::selectMain(const std::string& item) {
    const std::vector<std::string> items = mainItems();
    const auto it = std::find(items.begin(), items.end(), item);
    selected_ = it == items.end() ? 0 : static_cast<int>(it - items.begin());
}

std::vector<std::pair<std::string, std::string>> Menu::rows() const {
    std::vector<std::pair<std::string, std::string>> out;
    if (screen_ == Screen::Settings && group_.empty()) {
        for (const std::string& g : dangine::settingGroups()) out.emplace_back(g, "");
    } else if (screen_ == Screen::Settings) {
        const auto list = groupSettings();
        for (std::size_t i = 0; i < list.size(); ++i) {
            const bool waiting = capturing_ && static_cast<int>(i) == selected_;
            out.emplace_back(list[i]->label, waiting ? "press a key" : dangine::settingText(*list[i]));
        }
    } else if (screen_ == Screen::Debug) {
        for (const DebugItem& d : debug_) out.emplace_back(d.label, d.value ? d.value() : "");
    }
    return out;
}

std::vector<const dangine::Setting*> Menu::groupSettings() const {
    std::vector<const dangine::Setting*> out;
    for (const dangine::Setting& s : dangine::settingsList()) {
        if (s.group == group_) out.push_back(&s);
    }
    return out;
}

int Menu::itemCount() const {
    return screen_ == Screen::Main ? static_cast<int>(mainItems().size()) : static_cast<int>(rows().size()) + 1;
}

Menu::Action Menu::back() {
    if (capturing_) { // Esc cancels a key capture
        capturing_ = false;
        return Action::None;
    }
    if (screen_ == Screen::Settings && !group_.empty()) { // group -> list of groups
        const auto& groups = dangine::settingGroups();
        const auto it = std::find(groups.begin(), groups.end(), group_);
        selected_ = it == groups.end() ? 0 : static_cast<int>(it - groups.begin());
        group_.clear();
        return Action::None;
    }
    if (screen_ == Screen::Settings || screen_ == Screen::Debug) {
        const std::string from = screen_ == Screen::Settings ? "Settings" : "Debug";
        screen_ = Screen::Main;
        selectMain(from); // back onto the item you came from
        return Action::None;
    }
    return inGame_ ? Action::Resume : Action::None;
}

Menu::Action Menu::choose(const std::string& label) {
    const std::vector<std::string> items = mainItems();
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (lower(items[i]).find(lower(label)) != std::string::npos) {
            screen_ = Screen::Main;
            return activate(static_cast<int>(i), 1);
        }
    }
    return Action::None;
}

Menu::Action Menu::activate(int index, int direction) {
    if (screen_ == Screen::Settings && group_.empty()) {
        const auto& groups = dangine::settingGroups();
        if (index >= static_cast<int>(groups.size())) return back(); // "Back"
        group_ = groups[static_cast<std::size_t>(index)];
        selected_ = 0;
        return Action::None;
    }
    if (screen_ == Screen::Settings) {
        const auto list = groupSettings();
        if (index >= static_cast<int>(list.size())) return back(); // "Back"
        const dangine::Setting& s = *list[static_cast<std::size_t>(index)];
        if (s.kind == dangine::Setting::Kind::Key) capturing_ = direction > 0;
        else dangine::stepSetting(s, direction);
        return Action::None;
    }
    if (screen_ == Screen::Debug) {
        if (index >= static_cast<int>(debug_.size())) return back();
        const DebugItem& d = debug_[static_cast<std::size_t>(index)];
        if (d.act && (direction > 0 || (d.value && !d.value().empty()))) d.act(); // Left only toggles
        return Action::None;
    }
    const std::string item = mainItems()[static_cast<std::size_t>(index)];
    if (item == "Continue") return Action::Resume;
    if (item == "New game") return Action::NewGame;
    if (item == "The gallery") return Action::Gallery;
    if (item == "Quit") return Action::Quit;
    if (item == "Settings" || item == "Debug") {
        screen_ = item == "Settings" ? Screen::Settings : Screen::Debug;
        selected_ = 0;
    }
    return Action::None;
}

Menu::Action Menu::update(const dangine::Input& in) {
    if (!isOpen()) return Action::None;
    if (capturing_) { // the next key (or a click: Mouse 1) becomes the binding; Esc (back()) cancels
        std::optional<Key> k = in.anyPressed();
        if (!k && in.pointerClicked()) k = Key::MouseLeft;
        if (k && *k != Key::Escape) {
            const auto list = groupSettings();
            if (selected_ < static_cast<int>(list.size())) dangine::cvars().set(list[static_cast<std::size_t>(selected_)]->cvar, dangine::keyName(*k));
            capturing_ = false;
        }
        return Action::None;
    }
    const int n = itemCount();
    if (in.pressed(Key::Up) || in.pressed(Key::W)) selected_ = (selected_ + n - 1) % n;
    if (in.pressed(Key::Down) || in.pressed(Key::S)) selected_ = (selected_ + 1) % n;
    selected_ = std::clamp(selected_, 0, n - 1);

    // Mouse: hovering selects (only when it moves, so the keyboard still works); clicking activates.
    const glm::vec2 p = in.pointer();
    int hovered = -1;
    for (std::size_t i = 0; i < boxes_.size(); ++i) {
        const Box& b = boxes_[i];
        if (p.x >= b.x && p.x < b.x + b.w && p.y >= b.y && p.y < b.y + b.h) hovered = static_cast<int>(i);
    }
    if (hovered >= 0 && p != lastPointer_) selected_ = hovered;
    lastPointer_ = p;
    if (hovered >= 0 && in.pointerClicked()) return activate(hovered, 1);

    if (screen_ != Screen::Main && selected_ < itemCount() - 1) {
        if (in.pressed(Key::Left) || in.pressed(Key::A)) return activate(selected_, -1);
        if (in.pressed(Key::Right) || in.pressed(Key::D)) return activate(selected_, 1);
    }
    if (in.pressed(Key::Return) || in.pressed(Key::Space) || in.pressed(Key::E)) return activate(selected_, 1);
    return Action::None;
}

void Menu::draw(dangine::Renderer& r, double time) {
    if (!isOpen()) return;
    const glm::vec2 ui = r.uiSize();
    const float w = ui.x, h = ui.y;
    r.drawRect(0, 0, w, h, {0.02f, 0.02f, 0.03f, inGame_ ? 0.72f : 0.55f});
    boxes_.clear();

    const float titlePx = std::max(2.0f, std::floor(h / 70.0f));
    float y = std::floor(h * 0.12f);
    if (screen_ == Screen::Main) {
        blockTitle(r, "SANDBOX", w / 2, y, titlePx, time); // the game's name, not the engine's
        y += 7 * titlePx + 8;
        const std::string tag = "- a dungeon crawler in Greyhollow Vale -";
        shadowText(r, std::floor((w - dangine::textWidth(tag)) / 2), y, tag, kDim);
        y += 24;
        const std::vector<std::string> items = mainItems();
        for (std::size_t i = 0; i < items.size(); ++i) {
            const bool sel = static_cast<int>(i) == selected_;
            const std::string label = sel ? "> " + items[i] + " <" : items[i];
            const float tw = dangine::textWidth(label), x = std::floor((w - tw) / 2);
            if (sel) r.drawRect(x - 8, y - 3, tw + 16, kRow - 1, {0.95f, 0.75f, 0.35f, 0.14f});
            shadowText(r, x, y, label, sel ? kGold : kText);
            boxes_.push_back({std::floor(w * 0.3f), y - 3, std::floor(w * 0.4f), kRow});
            y += kRow;
        }
    } else {
        const std::string title = screen_ == Screen::Debug ? "- DEBUG -"
                                  : group_.empty()         ? "- SETTINGS -"
                                                           : "- " + upper(group_) + " -";
        shadowText(r, std::floor((w - dangine::textWidth(title)) / 2), y, title, kGold);
        y += 22;
        const auto list = rows();
        const float left = std::floor(w * 0.2f), right = std::floor(w * 0.8f);
        // Rows shrink (down to 11 px) so Back stays clear of the help line on long screens.
        const float row = std::clamp(std::floor((h - 30.0f - y) / static_cast<float>(list.size() + 2)), 11.0f, kRow);
        for (std::size_t i = 0; i <= list.size(); ++i) {
            const bool sel = static_cast<int>(i) == selected_;
            if (sel) r.drawRect(left - 8, y - 3, right - left + 16, row - 1, {0.95f, 0.75f, 0.35f, 0.14f});
            if (i == list.size()) {
                const std::string back = sel ? "> Back <" : "Back";
                shadowText(r, std::floor((w - dangine::textWidth(back)) / 2), y + 4, back, sel ? kGold : kText);
                boxes_.push_back({left - 8, y + 1, right - left + 16, row});
                break;
            }
            shadowText(r, left, y, list[i].first, sel ? kGold : kText);
            const std::string& value = list[i].second;
            const std::string open = screen_ == Screen::Settings ? "< open >" : "< run >";
            const std::string v = value.empty() ? (sel ? open : "") : sel ? "< " + value + " >" : value;
            const glm::vec4 on{0.55f, 0.9f, 0.55f, 1.0f};
            shadowText(r, right - dangine::textWidth(v), y, v, sel ? kGold : value == "ON" ? on : kText);
            boxes_.push_back({left - 8, y - 3, right - left + 16, row});
            y += row;
        }
    }
    const std::string help = capturing_ ? "Press a key or click to bind   Esc cancel"
                             : screen_ != Screen::Main ? "Up/Down choose   Left/Right change   Esc back"
                                                         : "Up/Down choose   Enter select" ;
    shadowText(r, std::floor((w - dangine::textWidth(help)) / 2), h - 14, help, kDim);
}
