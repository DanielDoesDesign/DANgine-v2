#include "scenes/settings_state.h"

#include "ui/panels/settings/settings_panel.h"

#include <dangine/renderer.h>

#include <vector>

namespace squadfare {

using namespace dangine;

void SettingsState::enter(Scene&) {
    const std::vector<std::string> running = machine_.running(); // bottom first, this one on top already
    beneath_ = running.size() >= 2 ? running[running.size() - 2] : std::string();
    panels_.define("settings", [this] { return settingsMediator([this] { back(); }); });
    panels_.open("settings");
}

void SettingsState::exit(Scene&) { panels_.closeAll(); }

void SettingsState::back() {
    if (!beneath_.empty()) machine_.go(beneath_); // resumes it as it was
}

void SettingsState::render(Scene&, SceneFrame& f) {
    if (beneath_ == "menu") { // the title's canvas: the frame's pixels
        const Canvas2D r = f.frame.renderer.pixel2d();
        panels_.frame(r, r.size());
        return;
    }
    panels_.frame(f.frame.renderer.hud(), f.frame.renderer.screenCanvas()); // the pause menu's: the screen layer
}

bool SettingsState::onEscape(Scene&) {
    if (!panels_.back()) back(); // the mediator takes it (it closes and goes back)
    return true;
}

} // namespace squadfare
