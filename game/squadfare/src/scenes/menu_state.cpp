#include "scenes/menu_state.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/image.h>
#include <dangine/scene.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace squadfare {

using namespace dangine;

void MenuState::enter(Scene& scene) {
    renderer_ = scene.renderer;
    if (renderer_) {
        const ImageData image = decodeImage("assets/images/bg3.png");
        backdrop_ = uploadImage(*renderer_, image, "menu backdrop");
        backdropSize_ = {static_cast<float>(image.width), static_cast<float>(image.height)};
    }
    goTo(page_);
}

void MenuState::exit(Scene&) {
    if (renderer_ && backdrop_) renderer_->destroyTexture(backdrop_);
    backdrop_ = 0;
}

void MenuState::goTo(Page page) {
    page_ = page;
    if (page == Page::Title) menu_.reset();
    else levels_.open(); // scans the maps again
}

void MenuState::render(Scene&, SceneFrame& f) {
    Renderer& r = f.frame.renderer;
    r.setUILayer(UILayer::Frame);
    r.clear({0.0f, 0.0f, 0.0f, 1.0f});
    const glm::vec2 canvas = r.uiSize();
    // The backdrop: TextureRect, stretch_mode 5 (keep aspect, centred), modulate 0.17.
    if (backdrop_ && backdropSize_.x > 0.0f && backdropSize_.y > 0.0f) {
        const float scale = std::min(canvas.x / backdropSize_.x, canvas.y / backdropSize_.y);
        const glm::vec2 size = backdropSize_ * scale;
        const glm::vec2 at = glm::floor((canvas - size) * 0.5f);
        r.drawImage(backdrop_, at.x, at.y, size.x, size.y, {0.0f, 0.0f, 1.0f, 1.0f}, {0.173f, 0.173f, 0.173f, 1.0f});
    }
    const ScreenPointer p = screenPointer(r, canvas);
    if (page_ == Page::Title) {
        switch (menu_.draw(r, canvas, p)) {
        case MainMenu::Choice::Start: goTo(Page::Levels); break; // SceneRouter.go_to_game
        case MainMenu::Choice::Options: break;                    // main_menu.gd: pass
        case MainMenu::Choice::Quit: console().exec("quit"); break;
        case MainMenu::Choice::None: break;
        }
        return;
    }
    switch (levels_.draw(r, canvas, p)) {
    case LevelSelect::Choice::Back: goTo(Page::Title); break;
    case LevelSelect::Choice::Play: // SceneRouter.go_to_gameplay(meta, mode)
        if (const LevelEntry* level = levels_.level()) {
            cvars().set("sf_game_type", levels_.gameType().mode);
            cvars().set("sf_team", std::to_string(levels_.team()));
            cvars().set("sf_start_level", level->name);
            machine_.go("level");
        }
        break;
    case LevelSelect::Choice::None: break;
    }
}

bool MenuState::onEscape(Scene&) {
    if (page_ != Page::Levels) return false; // the title: the engine's own Escape
    goTo(Page::Title);
    return true;
}

} // namespace squadfare
