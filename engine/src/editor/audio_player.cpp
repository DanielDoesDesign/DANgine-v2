// The editor's music and sound player (audio_player.h).
#include <dangine/editor/audio_player.h>

#include <dangine/audio.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor.h>
#include <dangine/sound.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <random>
#include <vector>

namespace dangine {

namespace {

enum LoopMode { kLoopOff, kLoopAll, kLoopOne };
const char* kLoopLabels[] = {"Loop: off", "Loop: all", "Loop: one"};

struct PlayerState {
    std::string picked, filter;
    int show = 0;          // the library: 0 all, 1 sounds, 2 music
    VoiceId voice = 0;     // the picked sound's last voice
    float volume = 1.0f, pitch = 1.0f, fade = 0.0f;
    int loop = kLoopAll;   // music: at a track's end the next (all), the same (one) or nothing (off, after the last)
    bool shuffle = false;  // the next at random (never the same twice running)
    int bus = static_cast<int>(Bus::Sfx);
    std::vector<std::string> history; // the tracks before, for Previous in shuffle
    // Who has the music. The studio has its own (its track, saved in editor_settings.json). In play
    // and Quick Edit it is the game's: the player shows what plays, and using it changes the game's
    // music (`taken`: the game's music players hold still) until "Game's music" hands it back.
    std::string want;      // the music the player started and expects playing ("" none: stopped)
    bool studio = false, taken = false, loaded = false;
    std::string seen;      // the game's track last frame (the player follows it while not taken)
    std::string gameWant;  // the game's music, taken, while the studio has its own
    float gameAt = 0.0f;
    std::string studioTrack;
    bool studioPlaying = false;
    float studioAt = 0.0f;
};
PlayerState& ps() {
    static PlayerState s;
    return s;
}

using json = nlohmann::json;

void loadState() {
    PlayerState& s = ps();
    if (s.loaded) return;
    s.loaded = true;
    const json j = editorSettingsEntry("audio_player");
    if (!j.is_object()) return;
    s.shuffle = j.value("shuffle", false);
    s.loop = std::clamp(j.value("loop", static_cast<int>(kLoopAll)), 0, 2);
    if (const auto st = j.find("studio"); st != j.end() && st->is_object()) {
        s.studioTrack = st->value("track", std::string());
        s.studioPlaying = st->value("playing", false);
        s.studioAt = st->value("position", 0.0f);
    }
}

void saveState() {
    PlayerState& s = ps();
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    if (s.studio) { // the studio's music as it is now
        const MusicState m = audio().music();
        s.studioTrack = s.want.empty() ? s.studioTrack : s.want;
        s.studioPlaying = !s.want.empty() && !m.paused;
        s.studioAt = !s.want.empty() && m.track == s.want ? m.position : 0.0f;
    }
    setEditorSettingsEntry("audio_player", {{"shuffle", s.shuffle},
                                            {"loop", s.loop},
                                            {"studio", {{"track", s.studioTrack}, {"playing", s.studioPlaying}, {"position", s.studioAt}}}});
}

// The player takes the music from the game's music players (they keep their place).
void takeMusic() {
    PlayerState& s = ps();
    if (s.studio || s.taken) return;
    s.taken = true;
    suspendMusicPlayers(true);
}

void playTrack(const std::string& name, float from = 0.0f) {
    PlayerState& s = ps();
    takeMusic();
    audio().playMusic(name, s.fade, s.loop == kLoopOne);
    if (from > 0.0f) audio().seekMusic(from);
    s.want = name;
    if (s.studio) saveState();
}

void stopTrack() {
    PlayerState& s = ps();
    takeMusic();
    audio().stopMusic(s.fade);
    s.want.clear();
    if (s.studio) saveState();
}

std::vector<const AudioAsset*> listOf(bool music) {
    std::vector<const AudioAsset*> out;
    for (const AudioAsset& a : audioAssets())
        if (a.music == music) out.push_back(&a);
    return out;
}

// The file after (dir 1) or before (-1) `current` in its kind's list: at random in shuffle (Previous:
// the one played before). `wrap` false: none after the last (or before the first).
const AudioAsset* stepFrom(const std::string& current, int dir, bool wrap) {
    PlayerState& s = ps();
    const AudioAsset* now = findAudioAsset(current);
    const std::vector<const AudioAsset*> list = listOf(now ? now->music : true);
    if (list.empty()) return nullptr;
    int at = -1;
    for (int i = 0; i < static_cast<int>(list.size()); ++i)
        if (list[static_cast<std::size_t>(i)]->name == current) at = i;
    if (s.shuffle && dir < 0 && !s.history.empty()) {
        const AudioAsset* back = findAudioAsset(s.history.back());
        s.history.pop_back();
        if (back) return back;
    }
    int next = 0;
    if (s.shuffle && dir > 0 && list.size() > 1) {
        static std::mt19937 rng{std::random_device{}()};
        next = std::uniform_int_distribution<int>(0, static_cast<int>(list.size()) - 2)(rng);
        if (at >= 0 && next >= at) ++next; // never the same twice running
    } else {
        next = at + dir;
        const int n = static_cast<int>(list.size());
        if (next < 0 || next >= n) {
            if (!wrap && at >= 0) return nullptr;
            next = (next % n + n) % n;
        }
    }
    if (dir > 0 && !current.empty()) {
        s.history.push_back(current);
        if (s.history.size() > 64) s.history.erase(s.history.begin());
    }
    return list[static_cast<std::size_t>(next)];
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
    if (a.music) return playTrack(a.name);
    s.voice = audio().play(a.name, {.bus = static_cast<Bus>(s.bus), .volume = s.volume, .pitch = s.pitch, .loop = s.loop == kLoopOne});
}

// Previous / Next: picks the file before or after the picked one and plays it.
void step(int dir) {
    PlayerState& s = ps();
    const std::string from = s.picked.empty() ? s.want : s.picked;
    if (const AudioAsset* a = stepFrom(from, dir, true)) {
        pickAudio(a->name);
        play(*a);
    }
}

const char* kBusLabels[] = {"Master", "Music", "SFX", "UI"};

} // namespace

static void giveBack(); // the game's music players have the music again (below)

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
        if (ImGui::Button("<<")) step(-1);
        ImGui::SetItemTooltip("Previous (in shuffle: the one played before)");
        ImGui::SameLine();
        if (ImGui::Button(mine && !paused ? "Pause" : "Play")) {
            if (!mine) play(*a);
            else if (a->music) au.pauseMusic(!m.paused);
            else au.setPaused(s.voice, !v->paused);
            if (a->music && s.studio) saveState();
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) a->music ? stopTrack() : au.stop(s.voice);
        ImGui::SameLine();
        if (ImGui::Button(">>")) step(1);
        ImGui::SetItemTooltip("Next (in shuffle: one at random)");
        ImGui::SameLine();
        if (ImGui::Checkbox("Shuffle", &s.shuffle)) saveState();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        if (ImGui::Combo("##loop", &s.loop, kLoopLabels, 3)) saveState();
        ImGui::SetItemTooltip("Off: the music stops after the last track. All: from the first again. One: the same track again (a sound repeats).");
        if (!s.studio && s.taken) {
            if (ImGui::Button("Game's music")) giveBack();
            ImGui::SetItemTooltip("The game's music again, from where it was: the player has it now (it holds in play too).");
        }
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

namespace {
const char* mixKey(const char* name) { return std::string_view(name) == kQuickMix ? "mix_quick" : "mix_studio"; }

// A face's mix, read from editor_settings.json the first time it is wanted.
Mix& editorMix(const char* name) {
    static bool loaded[2] = {false, false};
    bool& done = loaded[std::string_view(name) == kQuickMix ? 0 : 1];
    Mix& m = mix(name);
    if (done) return m;
    done = true;
    const nlohmann::json j = editorSettingsEntry(mixKey(name));
    if (!j.is_object()) return m;
    for (int i = 0; i < kBusCount; ++i) {
        const char* bus = busName(static_cast<Bus>(i));
        if (const auto v = j.find(bus); v != j.end() && v->is_number()) m.volume[i] = std::clamp(v->get<float>(), 0.0f, 1.0f);
        if (const auto mu = j.find(std::string(bus) + "_muted"); mu != j.end() && mu->is_boolean()) m.muted[i] = mu->get<bool>();
    }
    return m;
}

void saveEditorMix(const char* name) {
    const Mix& m = mix(name);
    nlohmann::json j = nlohmann::json::object();
    for (int i = 0; i < kBusCount; ++i) {
        const char* bus = busName(static_cast<Bus>(i));
        j[bus] = std::round(m.volume[i] * 1000.0f) / 1000.0f;
        j[std::string(bus) + "_muted"] = m.muted[i];
    }
    setEditorSettingsEntry(mixKey(name), j);
}
} // namespace

void useEditorMix(bool editing, bool studio) {
    if (!editing) return useMix(kGameMix);
    const char* name = studio ? kStudioMix : kQuickMix;
    editorMix(name);
    useMix(name);
}

void audioMixerPanel(bool compact) {
    AudioService& au = audio();
    const char* name = compact ? kQuickMix : kStudioMix; // this face's own mix
    Mix& m = editorMix(name);
    bool changed = false;
    for (int i = 0; i < kBusCount; ++i) {
        ImGui::PushID(i);
        if (ImGui::Checkbox("##mute", &m.muted[i])) changed = true;
        ImGui::SetItemTooltip("Mute");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(compact ? -ImGui::GetFontSize() * 4.0f : ImGui::GetFontSize() * 12.0f);
        ImGui::SliderFloat(kBusLabels[i], &m.volume[i], 0.0f, 1.0f, "%.2f"); // heard next frame (the active mix)
        if (ImGui::IsItemDeactivatedAfterEdit()) changed = true;            // saved once the drag ends
        ImGui::PopID();
    }
    if (changed) saveEditorMix(name);
    ImGui::TextDisabled("%s", compact ? "Quick Edit's own mix: the game's and the studio's are apart." : "The studio's own mix: the game's and Quick Edit's are apart.");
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
        if (ImGui::SmallButton("Stop##music")) stopTrack();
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

// The game's music players have the music again (from where they were).
static void giveBack() {
    PlayerState& s = ps();
    if (s.studio || !s.taken) return;
    s.taken = false;
    s.want.clear();
    audio().stopMusic(0.0f);
    suspendMusicPlayers(false);
}

void audioPlayerUpdate() {
    PlayerState& s = ps();
    AudioService& au = audio();
    if (!s.studio && !s.taken) { // the game's music: the player shows it
        const std::string now = au.music().track;
        if (now != s.seen && !now.empty() && (s.picked.empty() || s.picked == s.seen)) pickAudio(now);
        s.seen = now;
        return;
    }
    if (s.want.empty()) return;
    if (!au.music().track.empty()) return; // still playing (or paused)
    // The track ended: the same again, the next, or nothing after the last (loop off, no shuffle).
    const AudioAsset* next = s.loop == kLoopOne ? findAudioAsset(s.want) : stepFrom(s.want, 1, s.loop == kLoopAll || s.shuffle);
    if (!next) {
        s.want.clear();
        if (s.studio) saveState();
        return;
    }
    if (s.picked == s.want || s.picked.empty()) pickAudio(next->name); // the player follows the music
    playTrack(next->name);
}

void audioPlayerSetStudio(bool on) {
    PlayerState& s = ps();
    if (on == s.studio) return;
    loadState();
    AudioService& au = audio();
    if (on) { // the game's music players let go; the studio's music as it was left
        s.gameWant = s.taken ? s.want : std::string(); // the game's music as the player set it, for coming back
        s.gameAt = s.taken && !s.want.empty() && au.music().track == s.want ? au.music().position : 0.0f;
        suspendMusicPlayers(true);
        s.studio = true;
        s.want.clear();
        if (s.studioPlaying && findAudioAsset(s.studioTrack)) {
            au.playMusic(s.studioTrack, 0.0f, s.loop == kLoopOne);
            if (s.studioAt > 0.0f) au.seekMusic(s.studioAt);
            s.want = s.studioTrack;
        } else {
            au.stopMusic(0.0f);
        }
        if (!s.studioTrack.empty()) pickAudio(s.studioTrack);
        return;
    }
    saveState(); // where the studio's music was, then the game's again where it was
    s.studio = false;
    s.want.clear();
    au.stopMusic(0.0f);
    if (!s.taken) return suspendMusicPlayers(false); // the game's music players go on
    if (!s.gameWant.empty()) { // the track the player had set for the game
        au.playMusic(s.gameWant, 0.0f, s.loop == kLoopOne);
        if (s.gameAt > 0.0f) au.seekMusic(s.gameAt);
        s.want = s.gameWant;
    }
}

void registerAudioPlayerCommands() {
    console().addCommand("ed_audio", "ed_audio [file]: pick a file in the editor's audio player (the studio's Audio tab, Quick Edit's Audio player), and its state",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) {
                                 pickAudio(a[1]);
                                 if (ps().picked != a[1] && !findAudioAsset(a[1])) out += std::format("no file '{}' (snd_list)\n", a[1]);
                             }
                             const PlayerState& s = ps();
                             out += std::format("picked: {}\nplayer music: {} ({}{}{})\nbackend {}\n", s.picked.empty() ? "none" : s.picked,
                                                s.want.empty() ? "none" : s.want, s.studio ? "studio" : s.taken ? "taken from the game" : "the game's",
                                                s.shuffle ? ", shuffle" : "", s.loop == kLoopOne ? ", loop one" : s.loop == kLoopAll ? ", loop all" : ", loop off",
                                                audio().backend()) + audio().describe();
                         });
}

} // namespace dangine
