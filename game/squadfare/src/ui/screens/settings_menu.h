#pragma once
// The settings menu (Game/UI/Layers/menu_layer.tscn's SettingsMenu, Settings_menu.gd and
// Display_Settings.gd), opened by the pause menu's OPTIONS: "SETTINGS" over four tabs, Game, Display
// (the one open at first), Audio and Input, with APPLY and CLOSE (both hide it).
//
// As in the source, only RESOLUTION does anything: it sizes the window (640 x 360, 1280 x 720,
// 1920 x 1080; the engine's r_window_size). Nothing reads ENABLE DOWNSCALE or the DOWNSCALE FACTOR
// spin box and slider (Settings.low_res_changed and scale_factor_changed have no listeners): the
// slider sets the spin box (which stops at 5) and both set the label beside the slider.
// PLAYER NAME (LUMBERJACK), QUALITY and MUSIC SELECTION are not wired in the source either. VOLUME was
// not either; here it is the engine's master volume, with MUSIC, EFFECTS and UI VOLUME under it (the
// engine's buses), each saved to settings.json (kSettingsFile) as it changes.
// The Input tab is empty.
#include "ui/screens/widgets.h"

#include <string>

namespace squadfare {

// The player's settings (beside the exe): the audio volumes, loaded at start (dangine/settings.h).
inline constexpr const char* kSettingsFile = "settings.json";

class SettingsMenu {
public:
    // Over the pause menu while open. False once APPLY or CLOSE hid it.
    bool draw(const dangine::Canvas2D& r, glm::vec2 canvas, const ScreenPointer& p);

private:
    int tab_ = 1;          // current_tab = 1: Display
    float quality_ = 0.0f; // HSlider, 0..100
    int resolution_ = 0;   // the dropdown: _setup_dropdown fills it, the first item shows
    bool downscale_ = false;
    int spin_ = 1;              // DownscaleFactorSpinBox, 1..5, "x"
    float slider_ = 1.0f;       // DownscaleFactorSlider, 1..10
    std::string factorLabel_ = "10"; // Label2
    int music_ = 1; // "300x400", "BLAH": selected = 1
};

} // namespace squadfare
