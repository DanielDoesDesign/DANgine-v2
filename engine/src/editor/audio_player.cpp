// The editor's music and sound player (audio_player.h).
#include <dangine/editor/audio_player.h>

#include <dangine/audio.h>
#include <dangine/console.h>
#include <dangine/cvar.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <format>

namespace dangine {

namespace {

struct PlayerState {
    std::string picked, filter;
    int show = 0;          // the library: 0 all, 1 sounds, 2 music
    VoiceId voice = 0;     // the picked sound's last voice
    float volume = 1.0f, pitch = 1.0f, fade = 0.0f;
    bool loop = false;
    int bus = static_cast<int>(Bus::Sfx);
};
PlayerState& ps() {
    static PlayerState s;
    return s;
}

std::string clock(float seconds) {
    const int s = static_cast<int>(seconds);
    return std::format("{}:{:02}", s / 60, s % 60);
}

const VoiceInfo* voiceOf(const std::vector<VoiceInfo>& voices, VoiceId id) {
    for (const VoiceInfo& v : voices)
        if (v.id == id) return &v;
    return nullptr;
}

void play(const AudioAsset& a) {
    PlayerState& s = ps();
    AudioService& au = audio();
    if (a.music) return au.playMusic(a.name, s.fade, s.loop);
    s.voice = au.play(a.name, {.bus = static_cast<Bus>(s.bus), .volume = s.volume, .pitch = s.pitch, .loop = s.loop});
}

const char* kBusLabels[] = {"Master", "Music", "SFX", "UI"};

} // namespace

const std::string& audioPicked() { return ps().picked; }

void pickAudio(const std::string& name) {
    PlayerState& s = ps();
    if (const AudioAsset* a = findAudioAsset(name)) {
        s.picked = a->name;
        s.bus = static_cast<int>(a->music ? Bus::Music : Bus::Sfx);
    }
}

void audioLibraryPanel() {
    PlayerState& s = ps();
    if (ImGui::Button("Refresh")) refreshAudioAssets();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "filter", &s.filter);
    ImGui::RadioButton("All", &s.show, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Sounds", &s.show, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Music", &s.show, 2);
    ImGui::Separator();
    if (!ImGui::BeginTable("##library", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Length", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.5f);
    ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 3.0f);
    ImGui::TableHeadersRow();
    for (const AudioAsset& a : audioAssets()) {
        if ((s.show == 1 && a.music) || (s.show == 2 && !a.music)) continue;
        if (!s.filter.empty() && a.name.find(s.filter) == std::string::npos) continue;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (ImGui::Selectable(a.name.c_str(), a.name == s.picked, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
            pickAudio(a.name);
            if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) play(a);
        }
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", a.length > 0.0f ? std::format("{:.2f} s", a.length).c_str() : "?");
        ImGui::TableNextColumn();
        ImGui::TextDisabled("%s", a.format.c_str());
    }
    ImGui::EndTable();
}

void audioPlayerPanel(bool compact) {
    PlayerState& s = ps();
    AudioService& au = audio();
    if (compact) { // Quick Edit: the file picked from a list here
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##file", s.picked.empty() ? "pick a sound or track" : s.picked.c_str(), ImGuiComboFlags_HeightLarge)) {
            for (const AudioAsset& a : audioAssets())
                if (ImGui::Selectable(a.name.c_str(), a.name == s.picked)) pickAudio(a.name);
            ImGui::EndCombo();
        }
    }
    const AudioAsset* a = s.picked.empty() ? nullptr : findAudioAsset(s.picked);
    if (!a) {
        if (!compact) ImGui::TextDisabled("Pick a file in the library (a double click plays it).");
    } else {
        if (!compact) {
            ImGui::TextUnformatted(a->name.c_str());
            ImGui::TextDisabled("%s, %s%s", a->format.c_str(), a->length > 0.0f ? std::format("{:.2f} s", a->length).c_str() : "length unknown",
                                a->rate > 0 ? std::format(", {} Hz, {} ch", a->rate, a->channels).c_str() : "");
        }
        const MusicState m = au.music();
        const std::vector<VoiceInfo> voices = au.voices();
        const VoiceInfo* v = voiceOf(voices, s.voice);
        const bool mine = a->music ? m.track == a->name : v && v->sound == a->name;
        const bool paused = a->music ? m.paused : v && v->paused;
        if (ImGui::Button(mine && !paused ? "Pause" : "Play")) {
            if (!mine) play(*a);
            else if (a->music) au.pauseMusic(!m.paused);
            else au.setPaused(s.voice, !v->paused);
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) a->music ? au.stopMusic(s.fade) : au.stop(s.voice);
        ImGui::SameLine();
        ImGui::Checkbox("Loop", &s.loop);
        // Where it is: the music's position (dragged: a seek), a sound's progress.
        const float length = a->music ? m.length : (v ? v->length : a->length);
        float at = mine ? (a->music ? m.position : v->time) : 0.0f;
        ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 6.0f);
        if (a->music && mine) {
            if (ImGui::SliderFloat("##seek", &at, 0.0f, std::max(length, 0.01f), "")) au.seekMusic(at);
        } else {
            ImGui::ProgressBar(length > 0.0f ? at / length : 0.0f, ImVec2(-ImGui::GetFontSize() * 6.0f, 0), "");
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s / %s", clock(at).c_str(), length > 0.0f ? clock(length).c_str() : "?");
        if (a->music) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
            ImGui::SliderFloat("Fade", &s.fade, 0.0f, 5.0f, "%.1f s");
        } else {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
            if (ImGui::SliderFloat("Volume", &s.volume, 0.0f, 1.0f, "%.2f") && v) au.setVolume(s.voice, s.volume);
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
            if (ImGui::SliderFloat("Pitch", &s.pitch, 0.25f, 4.0f, "%.2f", ImGuiSliderFlags_Logarithmic) && v) au.setPitch(s.voice, s.pitch);
            if (!compact) {
                ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
                ImGui::Combo("Bus", &s.bus, kBusLabels + 1, kBusCount - 1); // not Master: every bus feeds it
                s.bus = std::clamp(s.bus, 1, kBusCount - 1);
            }
        }
    }
    if (compact) {
        ImGui::Separator();
        audioMixerPanel(true);
    }
}

void audioMixerPanel(bool compact) {
    AudioService& au = audio();
    for (int i = 0; i < kBusCount; ++i) {
        const Bus bus = static_cast<Bus>(i);
        ImGui::PushID(i);
        bool muted = au.busMuted(bus);
        if (ImGui::Checkbox("##mute", &muted)) au.setBusMuted(bus, muted);
        ImGui::SetItemTooltip("Mute");
        ImGui::SameLine();
        float volume = au.busVolume(bus);
        ImGui::SetNextItemWidth(compact ? -ImGui::GetFontSize() * 4.0f : ImGui::GetFontSize() * 12.0f);
        if (ImGui::SliderFloat(kBusLabels[i], &volume, 0.0f, 1.0f, "%.2f")) // the cvar: kept with the settings, applied next frame
            cvars().set(std::format("snd_{}", busName(bus)), std::format("{:.3f}", volume));
        ImGui::PopID();
    }
    if (compact) return;
    ImGui::Separator();
    std::vector<std::string> names{"null"};
    for (const std::string& b : services().backends<AudioService>()) names.push_back(b);
    const std::string now = au.backend();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 10.0f);
    if (ImGui::BeginCombo("Backend", now.c_str())) {
        for (const std::string& n : names)
            if (ImGui::Selectable(n.c_str(), n == now)) cvars().set("snd_backend", n);
        ImGui::EndCombo();
    }
    if (now == "simulated") ImGui::TextDisabled("Silent: voices and music run on a clock (no sound library yet).");
    else if (now == "null") ImGui::TextDisabled("Nothing plays.");
}

void audioVoicesPanel() {
    AudioService& au = audio();
    const MusicState m = au.music();
    ImGui::SeparatorText("Music");
    if (m.track.empty()) ImGui::TextDisabled("none");
    else {
        ImGui::Text("%s%s  %s / %s%s", m.track.c_str(), m.paused ? " (paused)" : "", clock(m.position).c_str(), m.length > 0.0f ? clock(m.length).c_str() : "?",
                    m.fade < 1.0f ? std::format("  fade {:.2f}", m.fade).c_str() : "");
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop##music")) au.stopMusic(0.0f);
    }
    const std::vector<VoiceInfo> voices = au.voices();
    ImGui::SeparatorText(std::format("Sounds ({})", voices.size()).c_str());
    if (!voices.empty() && ImGui::SmallButton("Stop all")) au.stopAll();
    for (const VoiceInfo& v : voices) {
        ImGui::PushID(static_cast<int>(v.id));
        if (ImGui::SmallButton("x")) au.stop(v.id);
        ImGui::SameLine();
        ImGui::Text("%u %s  %s  %.2f / %.2f s%s%s", v.id, v.sound.c_str(), busName(v.params.bus), v.time, v.length, v.params.loop ? "  loop" : "",
                    v.params.position ? "  3D" : "");
        ImGui::PopID();
    }
}

void registerAudioPlayerCommands() {
    console().addCommand("ed_audio", "ed_audio [file]: pick a file in the editor's audio player (the studio's Audio tab, Quick Edit's Audio player), and its state",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) {
                                 pickAudio(a[1]);
                                 if (ps().picked != a[1] && !findAudioAsset(a[1])) out += std::format("no file '{}' (snd_list)\n", a[1]);
                             }
                             out += std::format("picked: {}\nbackend {}\n", ps().picked.empty() ? "none" : ps().picked, audio().backend()) + audio().describe();
                         });
}

} // namespace dangine
