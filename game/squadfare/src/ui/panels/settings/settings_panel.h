#pragma once
// The settings panel (Game/UI/Layers/menu_layer.tscn's SettingsMenu, Settings_menu.gd and
// Display_Settings.gd): its document is assets/ui/panels/settings.rml, shown by the settings state
// (scenes/settings_state.h) over the title screen or the pause menu. "SETTINGS" over four tabs, Game,
// Display (the one open at first), Audio and Input, with APPLY and CLOSE (both close it).
//
// As in the source, only RESOLUTION does anything: it sizes the window (640 x 360, 1280 x 720,
// 1920 x 1080; the engine's r_window_size). Nothing reads ENABLE DOWNSCALE or the DOWNSCALE FACTOR
// spin box and slider (Settings.low_res_changed and scale_factor_changed have no listeners): the
// slider sets the spin box (which stops at 5) and both set the label beside the slider. PLAYER NAME
// (LUMBERJACK), QUALITY and MUSIC SELECTION are not wired in the source either; they keep their values
// for the run. VOLUME was not either: here it is the game's mix (audio.h), the engine's master volume,
// with MUSIC, EFFECTS and UI VOLUME under it (the snd_* cvars), each saved to settings.json
// (kSettingsFile) as it changes. Quick Edit's and the studio's mixes are their own. RANDOM MUSIC (not
// in the source) under them: a level's music from a random track, on at random (sf_music_random), saved
// there too. The Input tab is empty.
#include <dangine/ui/panel_manager.h>

#include <functional>
#include <memory>

namespace squadfare {

// The player's settings (beside the exe): the game's audio mix, loaded at start (dangine/settings.h).
inline constexpr const char* kSettingsFile = "settings.json";

// The game's own options in kSettingsFile (sf_music_random), read after dangine::loadSettings (which
// keeps only the engine's settings).
void loadGameOptions();

// `done`: APPLY, CLOSE or Escape closed it.
std::unique_ptr<dangine::ui::Mediator> settingsMediator(std::function<void()> done);

} // namespace squadfare
