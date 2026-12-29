#include <dangine/ui/ui_sounds.h>

#include <dangine/audio.h>
#include <dangine/sound.h>

#include <chrono>

namespace dangine::ui {

namespace {
VoiceId g_last = 0; // the UI sound playing (a new one cuts it)
std::chrono::steady_clock::time_point g_lastSlider{};
constexpr std::chrono::milliseconds kSliderTick{80}; // UISoundRouter's SLIDER_TICK_SEC
} // namespace

const char* uiSoundEvent(UiSound sound) {
    switch (sound) {
    case UiSound::Hover: return "ui_hover";
    case UiSound::Down: return "ui_down";
    case UiSound::Cancel: return "ui_cancel";
    case UiSound::Error: return "ui_error";
    case UiSound::DropdownOpen: return "ui_dropdown_open";
    case UiSound::DropdownSelect: return "ui_dropdown_select";
    case UiSound::Slider: return "ui_slider";
    }
    return "";
}

void playUiSound(UiSound sound) {
    if (sound == UiSound::Slider) {
        const auto now = std::chrono::steady_clock::now();
        if (now - g_lastSlider < kSliderTick) return;
        g_lastSlider = now;
    }
    const SoundEvent* event = findSoundEvent(uiSoundEvent(sound));
    if (!event || event->files.empty()) return;
    if (g_last) audio().stop(g_last);
    g_last = playSoundEvent(event->id);
}

} // namespace dangine::ui
