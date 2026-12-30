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
#include <deque>
#include <map>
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

void AudioService::setListener(const glm::vec3& position, const glm::vec3& forward, const glm::vec3& up) {
    listener_ = {position, forward, up};
    listenerChanged();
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
    listener_ = old->listener_;
    listenerChanged();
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

bool readMp3Info(const std::string& path, float& length, int& channels, int& rate) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff fileSize = in.tellg();
    in.seekg(0);
    std::vector<unsigned char> head(static_cast<std::size_t>(std::min<std::streamoff>(fileSize, 256 * 1024)));
    if (!in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()))) return false;
    std::size_t at = 0;
    if (head.size() > 10 && std::memcmp(head.data(), "ID3", 3) == 0) // an ID3v2 tag first: its size is 4 x 7 bits
        at = 10 + ((head[6] & 0x7f) << 21 | (head[7] & 0x7f) << 14 | (head[8] & 0x7f) << 7 | (head[9] & 0x7f));
    static const int kBitrates[2][16] = {{0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},  // MPEG-1 layer III
                                         {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}}; // MPEG-2/2.5 layer III
    static const int kRates[3][3] = {{44100, 48000, 32000}, {22050, 24000, 16000}, {11025, 12000, 8000}};
    for (; at + 4 < head.size(); ++at) { // the first frame header: 11 sync bits, layer III
        const unsigned char* h = head.data() + at;
        if (h[0] != 0xff || (h[1] & 0xe0) != 0xe0 || ((h[1] >> 1) & 3) != 1) continue;
        const int version = (h[1] >> 3) & 3; // 3 MPEG-1, 2 MPEG-2, 0 MPEG-2.5
        const int bitrateIndex = h[2] >> 4, rateIndex = (h[2] >> 2) & 3;
        if (version == 1 || bitrateIndex == 0 || bitrateIndex == 15 || rateIndex == 3) continue;
        const bool mpeg1 = version == 3;
        rate = kRates[mpeg1 ? 0 : version == 2 ? 1 : 2][rateIndex];
        channels = ((h[3] >> 6) & 3) == 3 ? 1 : 2;
        const int samplesPerFrame = mpeg1 ? 1152 : 576;
        // A Xing / Info frame (VBR) gives the frame count after the side information.
        const std::size_t side = mpeg1 ? (channels == 1 ? 17 : 32) : (channels == 1 ? 9 : 17);
        const std::size_t xing = at + 4 + side;
        if (xing + 12 < head.size() && (std::memcmp(&head[xing], "Xing", 4) == 0 || std::memcmp(&head[xing], "Info", 4) == 0) && (head[xing + 7] & 1)) {
            const std::uint32_t frames = head[xing + 8] << 24 | head[xing + 9] << 16 | head[xing + 10] << 8 | head[xing + 11];
            length = static_cast<float>(frames) * samplesPerFrame / static_cast<float>(rate);
            return true;
        }
        const int kbps = kBitrates[mpeg1 ? 0 : 1][bitrateIndex]; // constant bitrate: the audio's bytes over it
        length = static_cast<float>(fileSize - static_cast<std::streamoff>(at)) * 8.0f / (static_cast<float>(kbps) * 1000.0f);
        return true;
    }
    return false;
}

namespace {
std::vector<AudioAsset>& library() {
    static std::vector<AudioAsset> assets;
    return assets;
}
std::deque<AudioAsset>& extraFiles() { // addAudioFile's (a deque: the entries stay where they are)
    static std::deque<AudioAsset> files;
    return files;
}
bool g_scanned = false;

// A sound file's entry (its name left to the caller): format, size, and length, channels and rate when its
// header says (WAV, MP3).
AudioAsset describeAudioFile(const fs::path& file, const std::string& ext) {
    AudioAsset a;
    std::error_code ec;
    a.path = file.string();
    a.format = ext.substr(1);
    a.bytes = fs::file_size(file, ec);
    if (a.format == "wav") readWavInfo(a.path, a.length, a.channels, a.rate);
    else if (a.format == "mp3") readMp3Info(a.path, a.length, a.channels, a.rate);
    return a;
}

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
            AudioAsset a = describeAudioFile(it->path(), ext);
            a.name = fs::relative(it->path(), root, ec).generic_string();
            a.music = std::strcmp(folder, "music") == 0;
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
    if (stems == 1) return byStem;
    for (const AudioAsset& a : extraFiles())
        if (a.name == name) return &a;
    return nullptr;
}

const AudioAsset* addAudioFile(const std::string& path) {
    std::string name = path;
    std::replace(name.begin(), name.end(), '\\', '/');
    for (const AudioAsset& a : extraFiles())
        if (a.name == name) return &a;
    std::string ext = fs::path(name).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    std::error_code ec;
    if ((ext != ".wav" && ext != ".mp3" && ext != ".ogg" && ext != ".flac") || !fs::is_regular_file(name, ec)) return nullptr;
    AudioAsset a = describeAudioFile(name, ext);
    a.name = name;
    extraFiles().push_back(std::move(a));
    return &extraFiles().back();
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

struct Mixes {
    std::map<std::string, Mix, std::less<>> byName;
    std::string active = kGameMix;
};
Mixes& mixes() {
    static Mixes m;
    return m;
}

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
        if (!services().use<AudioService>(s.backend->value)) {
            log::warn("audio: backend '{}' did not start (snd_backends)", s.backend->value);
            // A module's backend that will not run falls back to the core's real one, miniaudio; a running
            // backend stays. With miniaudio down too, audio() starts the silent default (simulated).
            if (!services().running<AudioService>() && s.backend->value != "miniaudio") services().use<AudioService>("miniaudio");
        }
    }
    // The game's mix follows its cvars; the buses play the active mix (unchanged: untouched).
    Mix& game = mix(kGameMix);
    for (int i = 0; i < kBusCount; ++i) {
        if (s.volume[i]->modificationCount != s.volumeMod[i]) {
            s.volumeMod[i] = s.volume[i]->modificationCount;
            game.volume[i] = std::clamp(s.volume[i]->asFloat(), 0.0f, 1.0f);
        }
    }
    AudioService& a = audio();
    const Mix& now = mix(mixes().active);
    for (int i = 0; i < kBusCount; ++i) {
        const Bus bus = static_cast<Bus>(i);
        if (a.busVolume(bus) != now.volume[i]) a.setBusVolume(bus, now.volume[i]);
        if (a.busMuted(bus) != now.muted[i]) a.setBusMuted(bus, now.muted[i]);
    }
}

Mix& mix(std::string_view name) {
    auto& all = mixes().byName;
    auto it = all.find(name);
    if (it == all.end()) it = all.emplace(std::string(name), Mix{}).first;
    return it->second;
}

void useMix(std::string_view name) {
    if (mixes().active == name) return;
    mixes().active = std::string(name);
    mix(name); // made now, so the next frame plays it
}

const std::string& activeMix() { return mixes().active; }

void registerAudio() {
    registerBackend<AudioService>("simulated", [] { return makeSimulatedAudio(); });
    registerBackend<AudioService>("miniaudio", [] { return makeMiniaudioAudio(); });
    Settings& s = g_settings;
    s.backend = cvars().add("snd_backend", "miniaudio", "audio: the backend making the sound (snd_backends: miniaudio, simulated, null); hidden and scripted runs use simulated");
    const char* about[] = {"audio: the master volume (0..1)", "audio: the music bus's volume (0..1)", "audio: the sound effects bus's volume (0..1)",
                           "audio: the UI bus's volume (0..1)"};
    for (int i = 0; i < kBusCount; ++i) {
        s.volume[i] = cvars().add(std::format("snd_{}", kBusNames[i]), "1", about[i]);
        s.volumeMod[i] = ~0ull; // applied on the first sync
    }
    s.backendMod = ~0ull;

    watch("snd_voices", [] { return static_cast<double>(audio().voices().size()); }, "audio: sounds playing now");
    watch("snd_music_pos", [] { return static_cast<double>(audio().music().position); }, "audio: the music's position, seconds");
    watch("snd_listener_x", [] { return static_cast<double>(audio().listener().position.x); }, "audio: where the sound is heard from, x");
    watch("snd_listener_y", [] { return static_cast<double>(audio().listener().position.y); }, "audio: where the sound is heard from, y");
    watch("snd_listener_z", [] { return static_cast<double>(audio().listener().position.z); }, "audio: where the sound is heard from, z");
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
            else if (number(a[i], v) && numbers < 2) (numbers++ == 0 ? p.volume : p.pitch) = v; // more numbers: ignored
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
