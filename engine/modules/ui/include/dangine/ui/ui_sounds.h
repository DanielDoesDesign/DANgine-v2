#pragma once
// The UI's sounds (docs/engine/ui.md, "Sounds"): what the panel manager plays as the player uses a
// panel, after Squadfare's UISoundRouter. Each is a sound event the game names in its sounds table
// (assets/data/sounds.csv, dangine/sound.h); one the game has not named plays nothing.
//
//   ui_hover            the pointer enters a button, or the keys move the focus onto one
//   ui_down             a button is clicked
//   ui_cancel           Escape on a panel
//   ui_error            a disabled button is clicked
//   ui_dropdown_open    a <select> is clicked
//   ui_dropdown_select  a <select> picks an option
//   ui_slider           a range input moves (at most one each 0.08 s)
//
// One UI sound at a time, as the source's one UISFXPlayer: a new one cuts the one before.
// A button is a `button` or `select` element, one with the class `btn`, or one with the attribute
// `clickable` (a HUD's weapon slot: <div id="slot1" class="slot" clickable="1">).

namespace dangine::ui {

enum class UiSound { Hover, Down, Cancel, Error, DropdownOpen, DropdownSelect, Slider };

void playUiSound(UiSound sound);
const char* uiSoundEvent(UiSound sound); // "ui_hover", ...

} // namespace dangine::ui
