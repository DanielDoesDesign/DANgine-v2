#pragma once
// The HUD log panel (assets/ui/panels/log.rml): the source's HUDLog (LogTesterWithHUD.tscn, G_Logger's
// HUD output). It shows the engine log's HUD lines (log::hudEntries, the categories the game turns on in
// common/logging.cpp), the newest `log_hud_lines` of them, "[HH:MM:SS] [CATEGORY] text" coloured by
// level; hidden while there are none or the HUD output is off (log toggle_output hud).
#include <dangine/ui/panel_manager.h>

#include <memory>

namespace squadfare {

std::unique_ptr<dangine::ui::Mediator> logMediator();

} // namespace squadfare
