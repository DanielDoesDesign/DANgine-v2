#include "scenes/menu_state.h"
#include "scenes/scene_music.h"

#include "ui/panels/title/title_panel.h"

#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/image.h>
#include <dangine/log.h>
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
    panels_.define("title", [this] { return titleMediator([this] { pendingLevels_ = true; }, [this] { machine_.go("settings"); }); });
    goTo(page_);
    addSceneMusic(scene, "menu_music");
    watch("sf_select_map", [this] { return static_cast<double>(levels_.mapIndex()); }, "the level select's map: its index among the game type's maps");
    watch("ui_menu_panels", [this] { return panels_.empty() ? 0.0 : 1.0; }, "1 while the menu shows a dangine_ui panel (the title)");
}

void MenuState::exit(Scene&) {
    panels_.closeAll();
    if (renderer_ && backdrop_) renderer_->destroyTexture(backdrop_);
    backdrop_ = 0;
}

void MenuState::goTo(Page page) {
    page_ = page;
    panels_.closeAll();
    if (page == Page::Title) panels_.open("title");
    else levels_.open(); // scans the maps again
}

void MenuState::render(Scene&, SceneFrame& f) {
    f.frame.renderer.clear({0.0f, 0.0f, 0.0f, 1.0f});
    const Canvas2D r = f.frame.renderer.pixel2d(); // the menu, in the frame's pixels (stage A4)
    const glm::vec2 canvas = r.size();
    // The backdrop: TextureRect, stretch_mode 5 (keep aspect, centred), modulate 0.17.
    if (backdrop_ && backdropSize_.x > 0.0f && backdropSize_.y > 0.0f) {
        const float scale = std::min(canvas.x / backdropSize_.x, canvas.y / backdropSize_.y);
        const glm::vec2 size = backdropSize_ * scale;
        const glm::vec2 at = glm::floor((canvas - size) * 0.5f);
        r.drawImage(backdrop_, at.x, at.y, size.x, size.y, {0.0f, 0.0f, 1.0f, 1.0f}, {0.173f, 0.173f, 0.173f, 1.0f});
    }
    if (page_ == Page::Title) {
        panels_.frame(r, canvas);
        if (pendingLevels_) pendingLevels_ = false, goTo(Page::Levels);
        return;
    }
    switch (levels_.draw(r, canvas, screenPointer(r, canvas))) {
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
    if (page_ == Page::Title) return panels_.back(); // the title's mediator does not take it: the engine's Escape
    goTo(Page::Title);
    return true;
}

} // namespace squadfare
