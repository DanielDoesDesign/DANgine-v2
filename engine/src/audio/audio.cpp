// The audio service's shared part (audio.h): buses, the hand-over on a swap, the library of files,
// the cvars, commands and watches.
#include <dangine/audio.h>

#include "audio/audio_backends.h"

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/files.h>
#include <dangine/log.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>

namespace fs = std::filesystem;

namespace dangine {

namespace {
const char* kBusNames[] = {"master", "music", "sfx", "ui"};
}

const char* busName(Bus bus) { return kBusNames[static_cast<int>(bus)]; }

std::optional<Bus> busFromName(std::string_view name) {
    for (int i = 0; i < kBusCount; ++i)
        if (name == kBusNames[i]) return static_cast<Bus>(i);
    return std::nullopt;
}

// ---- The service's shared part ----

void AudioService::setBusVolume(Bus bus, float volume) {
    buses_[static_cast<int>(bus)].volume = std::clamp(volume, 0.0f, 1.0f);
    busChanged(bus);
}

void AudioService::setBusMuted(Bus bus, bool muted) {
    buses_[static_cast<int>(bus)].muted = muted;
    busChanged(bus);
}

float AudioService::heardVolume(Bus bus) const {
    const BusState& m = buses_[0];
    const BusState& b = buses_[static_cast<int>(bus)];
    if (m.muted || b.muted) return 0.0f;
    return bus == Bus::Master ? m.volume : m.volume * b.volume;
}

void AudioService::takeOver(Service& previous) {
    auto* old = dynamic_cast<AudioService*>(&previous);
    if (!old) return;
    buses_ = old->buses_;
    for (int i = 0; i < kBusCount; ++i) busChanged(static_cast<Bus>(i));
    const MusicState m = old->music();
    if (!m.track.empty() && m.playing) { // the music carries on where it was (the sounds end with the old backend)
        playMusic(m.track, 0.0f, m.loop);
        seekMusic(m.position);
        if (m.paused) pauseMusic(true);
    }
}

std::string AudioService::describe() const {
    std::string out = "  buses:";
    for (int i = 0; i < kBusCount; ++i) out += std::format(" {} {:.2f}{}", kBusNames[i], buses_[i].volume, buses_[i].muted ? " (muted)" : "");
    out += "\n";
    const MusicState m = music();
    if (m.track.empty()) out += "  music: none\n";
    else out += std::format("  music: {}{} {:.1f} / {:.1f} s{}\n", m.track, m.paused ? " (paused)" : "", m.position, m.length, m.loop ? ", looping" : "");
    for (const VoiceInfo& v : voices())
        out += std::format("  voice {}: {} on {}, {:.2f} / {:.2f} s, volume {:.2f}, pitch {:.2f}{}{}\n", v.id, v.sound, busName(v.params.bus), v.time, v.length,
                           v.params.volume, v.params.pitch, v.params.loop ? ", looping" : "", v.paused ? ", paused" : "");
    return out;
}

AudioService& audio() { return services().get<AudioService>(); }

// ---- The library ----

bool readWavInfo(const std::string& path, float& length, int& channels, int& rate) {
    std::ifstream in(path, std::ios::binary);
    char riff[12];
    if (!in.read(riff, 12) || std::memcmp(riff, "RIFF", 4) != 0 || std::memcmp(riff + 8, "WAVE", 4) != 0) return false;
    std::uint32_t byteRate = 0;
    bool haveFormat = false;
    while (in) { // chunks: "fmt " gives the rate, "data" the size
        char id[4];
        std::uint32_t size = 0;
        if (!in.read(id, 4) || !in.read(reinterpret_cast<char*>(&size), 4)) break;
        if (std::memcmp(id, "fmt ", 4) == 0 && size >= 16) {
            std::uint16_t format = 0, ch = 0;
            std::uint32_t sampleRate = 0;
            in.read(reinterpret_cast<char*>(&format), 2).read(reinterpret_cast<char*>(&ch), 2).read(reinterpret_cast<char*>(&sampleRate), 4);
            in.read(reinterpret_cast<char*>(&byteRate), 4);
            in.seekg(size - 12, std::ios::cur);
            channels = ch, rate = static_cast<int>(sampleRate), haveFormat = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            if (!haveFormat || byteRate == 0) return false;
            length = static_cast<float>(size) / static_cast<float>(byteRate);
            return true;
        } else {
            in.seekg(size + (size & 1u), std::ios::cur); // chunks are padded to even sizes
        }
    }
    return false;
}

namespace {
std::vector<AudioAsset>& library() {
    static std::vector<AudioAsset> assets;
    return assets;
}
bool g_scanned = false;

fs::path assetsRoot() {
    std::error_code ec;
    if (!sourceAssets().empty() && fs::is_directory(sourceAssets(), ec)) return sourceAssets();
    return fs::path(executableDir()) / "assets";
}
} // namespace

void refreshAudioAssets() {
    std::vector<AudioAsset>& out = library();
    out.clear();
    const fs::path root = assetsRoot();
    for (const char* folder : {"sounds", "music"}) {
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(root / folder, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".wav" && ext != ".mp3" && ext != ".ogg" && ext != ".flac") continue;
            AudioAsset a;
            a.name = fs::relative(it->path(), root, ec).generic_string();
            a.path = it->path().string();
            a.music = std::strcmp(folder, "music") == 0;
            a.format = ext.substr(1);
            a.bytes = it->file_size(ec);
            if (a.format == "wav") readWavInfo(a.path, a.length, a.channels, a.rate);
            out.push_back(std::move(a));
        }
    }
    std::sort(out.begin(), out.end(), [](const AudioAsset& a, const AudioAsset& b) { return a.name < b.name; });
    g_scanned = true;
}

const std::vector<AudioAsset>& audioAssets() {
    if (!g_scanned) refreshAudioAssets();
    return library();
}

const AudioAsset* findAudioAsset(std::string_view name) {
    const AudioAsset* byStem = nullptr;
    int stems = 0;
    for (const AudioAsset& a : audioAssets()) {
        if (a.name == name) return &a;
        if (fs::path(a.name).stem().string() == name) byStem = &a, ++stems;
    }
    return stems == 1 ? byStem : nullptr;
}

// ---- Cvars, commands, watches ----

namespace {
struct Settings {
    CVar* backend = nullptr;
    std::array<CVar*, kBusCount> volume{};
    std::uint64_t backendMod = 0;
    std::array<std::uint64_t, kBusCount> volumeMod{};
};
Settings g_settings;

bool number(const std::string& text, float& out) {
    try {
        std::size_t used = 0;
        out = std::stof(text, &used);
        return used == text.size();
    } catch (const std::exception&) {
        return false;
    }
}
} // namespace

void syncAudioSettings() {
    Settings& s = g_settings;
    if (!s.backend) return;
    if (s.backend->modificationCount != s.backendMod) {
        s.backendMod = s.backend->modificationCount;
        if (!services().use<AudioService>(s.backend->value)) log::warn("audio: no backend '{}' (snd_backends)", s.backend->value);
    }
    AudioService& a = audio();
    for (int i = 0; i < kBusCount; ++i) {
        if (s.volume[i]->modificationCount != s.volumeMod[i]) {
            s.volumeMod[i] = s.volume[i]->modificationCount;
            a.setBusVolume(static_cast<Bus>(i), s.volume[i]->asFloat());
        }
    }
}

void registerAudio() {
    registerBackend<AudioService>("simulated", [] { return makeSimulatedAudio(); });
    Settings& s = g_settings;
    s.backend = cvars().add("snd_backend", AudioService::kDefaultBackend, "audio: the backend making the sound (snd_backends: null, simulated, and those modules add)");
    const char* about[] = {"audio: the master volume (0..1)", "audio: the music bus's volume (0..1)", "audio: the sound effects bus's volume (0..1)",
                           "audio: the UI bus's volume (0..1)"};
    for (int i = 0; i < kBusCount; ++i) {
        s.volume[i] = cvars().add(std::format("snd_{}", kBusNames[i]), "1", about[i]);
        s.volumeMod[i] = ~0ull; // applied on the first sync
    }
    s.backendMod = ~0ull;

    watch("snd_voices", [] { return static_cast<double>(audio().voices().size()); }, "audio: sounds playing now");
    watch("snd_music_pos", [] { return static_cast<double>(audio().music().position); }, "audio: the music's position, seconds");
    watch("snd_music_playing", [] { return audio().music().playing && !audio().music().paused ? 1.0 : 0.0; }, "audio: 1 while music plays");

    Console& con = console();
    con.addCommand("snd_backends", "snd_backends: the audio backends there are (* the one in use)", [](const Console::Args&, std::string& out) {
        const std::string now = audio().backend();
        out += std::format("{} null\n", now == "null" ? "*" : " ");
        for (const std::string& b : services().backends<AudioService>()) out += std::format("{} {}\n", now == b ? "*" : " ", b);
    });
    con.addCommand("snd_list", "snd_list [filter]: the sound and music files under assets (name, length, format)", [](const Console::Args& a, std::string& out) {
        refreshAudioAssets();
        for (const AudioAsset& f : audioAssets()) {
            if (a.size() > 1 && f.name.find(a[1]) == std::string::npos) continue;
            out += std::format("{}  {}  {}\n", f.name, f.length > 0.0f ? std::format("{:.2f} s", f.length) : std::string("? s"), f.format);
        }
    });
    con.addCommand("snd_play", "snd_play <sound> [bus] [volume] [pitch] [loop]: play a sound (2D); prints its voice", [](const Console::Args& a, std::string& out) {
        if (a.size() < 2) return void(out += "usage: snd_play <sound> [bus] [volume] [pitch] [loop]\n");
        PlayParams p;
        int numbers = 0; // the first is the volume, the second the pitch
        for (std::size_t i = 2; i < a.size(); ++i) {
            float v = 0.0f;
            if (const auto bus = busFromName(a[i])) p.bus = *bus;
            else if (a[i] == "loop") p.loop = true;
            else if (number(a[i], v)) (numbers++ == 0 ? p.volume : p.pitch) = v;
        }
        const VoiceId id = audio().play(a[1], p);
        out += id ? std::format("voice {}\n", id) : std::format("not played ('{}': snd_list)\n", a[1]);
    });
    con.addCommand("snd_stop", "snd_stop [voice|all]: stop a sound, or every one", [](const Console::Args& a, std::string& out) {
        float id = 0.0f;
        if (a.size() > 1 && a[1] != "all" && number(a[1], id)) audio().stop(static_cast<VoiceId>(id));
        else audio().stopAll();
        out += "ok\n";
    });
    con.addCommand("snd_music", "snd_music <track> [fade] | stop [fade] | pause | resume | seek <s>: the music", [](const Console::Args& a, std::string& out) {
        AudioService& au = audio();
        float v = 0.0f;
        if (a.size() < 2) {
            const MusicState m = au.music();
            return void(out += m.track.empty() ? "no music\n" : std::format("{} {:.1f} / {:.1f} s{}\n", m.track, m.position, m.length, m.paused ? " (paused)" : ""));
        }
        if (a[1] == "stop") au.stopMusic(a.size() > 2 && number(a[2], v) ? v : 0.0f);
        else if (a[1] == "pause") au.pauseMusic(true);
        else if (a[1] == "resume") au.pauseMusic(false);
        else if (a[1] == "seek" && a.size() > 2 && number(a[2], v)) au.seekMusic(v);
        else au.playMusic(a[1], a.size() > 2 && number(a[2], v) ? v : 0.0f);
        const MusicState m = au.music();
        out += m.track.empty() ? "no music\n" : std::format("{} {:.1f} / {:.1f} s\n", m.track, m.position, m.length);
    });
    con.addCommand("snd_voices", "snd_voices: the audio service's state (buses, music, voices)", [](const Console::Args&, std::string& out) {
        out += std::format("backend {}\n", audio().backend()) + audio().describe();
    });
}

} // namespace dangine
