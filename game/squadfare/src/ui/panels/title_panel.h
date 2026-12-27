#pragma once
// The title screen as a dangine_ui panel (Screens/MainMenu/MainMenu.tscn, main_menu.gd): "PROJECT
// SQUADFARE" over START, OPTIONS and QUIT. Its mediator: START asks the game for the level select,
// OPTIONS does nothing (the source's handler is `pass`), QUIT closes the game.
#include <dangine/ui/panel_manager.h>

#include <functional>

namespace squadfare {

dangine::ui::Opened titlePanel(std::function<void()> start);

} // namespace squadfare
