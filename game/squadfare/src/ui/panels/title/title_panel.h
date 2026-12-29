#pragma once
// The title screen panel (Screens/MainMenu/MainMenu.tscn, main_menu.gd): its document is
// assets/ui/panels/title.rml ("PROJECT SQUADFARE" over START, OPTIONS and QUIT). Its mediator: START
// asks the game for the level select, OPTIONS for the settings (the source's handler is `pass`; the
// user's change, 2026-12-30), QUIT closes the game.
#include <dangine/ui/panel_manager.h>

#include <functional>
#include <memory>

namespace squadfare {

std::unique_ptr<dangine::ui::Mediator> titleMediator(std::function<void()> start, std::function<void()> options);

} // namespace squadfare
