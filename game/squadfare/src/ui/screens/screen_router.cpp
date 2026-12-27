#include "ui/screens/screen_router.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/levels.h>
#include <dangine/log.h>

namespace squadfare {

using namespace dangine;

void ScreenRouter::init() {
    cvars().add("sf_game_type", "free", "the game type the level select picked last (a level's modes entry: free, war, ctf, deathmatch)");
    cvars().add("sf_team", "1", "the team the level select picked last (1 blue, 2 red); the player stays on team 1 for now");
    console().addCommand("sf_screen", "sf_screen <menu|levels|pause|none>: open the title screen, the level select, the pause menu, or close the screens",
                         [this](const Console::Args& a, std::string& out) {
                             const std::string which = a.size() > 1 ? a[1] : "";
                             if (which == "menu") goTo(Screen::MainMenu);
                             else if (which == "levels") goTo(Screen::LevelSelect);
                             else if (which == "pause") return void(out += console().exec("scene_go paused"));
                             else if (which == "none") goTo(Screen::None);
                             else return void(out += "usage: sf_screen <menu|levels|pause|none>\n");
                             out += "screen " + which + "\n";
                         });
    watch("sf_screen", [this] { return static_cast<int>(screen_); }, "the screen up: 0 none (play), 1 title, 2 level select (the pause menu is the paused state: scenes)");
    const CVar* menu = cvars().find("sf_menu");
    if (menu && menu->asBool()) goTo(Screen::MainMenu);
}

void ScreenRouter::goTo(Screen screen) {
    screen_ = screen;
    if (screen == Screen::MainMenu) menu_.reset();
    if (screen == Screen::LevelSelect) levels_.open();
}

void ScreenRouter::tick(Scene& scene, bool& loaded) {
    if (pendingLevel_.empty()) return;
    const std::string name = std::move(pendingLevel_);
    pendingLevel_.clear();
    loaded = loadLevel(scene, name); // SceneRouter.go_to_gameplay
    if (!loaded) log::error("level select: '{}' did not load", name);
}

void ScreenRouter::draw(Renderer& r, glm::vec2 canvas) {
    if (screen_ == Screen::None) return;
    const ScreenPointer p = screenPointer(r, canvas);
    if (screen_ == Screen::MainMenu) {
        switch (menu_.draw(r, canvas, p)) {
        case MainMenu::Choice::Start: goTo(Screen::LevelSelect); break;
        case MainMenu::Choice::Options: break; // main_menu.gd: pass
        case MainMenu::Choice::Quit: console().exec("quit"); break;
        case MainMenu::Choice::None: break;
        }
        return;
    }
    switch (levels_.draw(r, canvas, p)) {
    case LevelSelect::Choice::Back: goTo(Screen::MainMenu); break;
    case LevelSelect::Choice::Play:
        cvars().set("sf_game_type", levels_.gameType().mode);
        cvars().set("sf_team", std::to_string(levels_.team()));
        pendingLevel_ = levels_.level()->name;
        goTo(Screen::None);
        break;
    case LevelSelect::Choice::None: break;
    }
}

bool ScreenRouter::escape(bool inLevel) {
    switch (screen_) {
    case Screen::LevelSelect: goTo(Screen::MainMenu); return true;
    case Screen::None: return false; // in a level the level state pauses
    case Screen::MainMenu: return false;
    }
    return false;
}

} // namespace squadfare
