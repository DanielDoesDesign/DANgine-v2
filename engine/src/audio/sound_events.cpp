// Sound events: the rows of assets/data/sounds.csv (sound.h), and the commands and watches over them.
#include <dangine/sound.h>

#include <dangine/console.h>
#include <dangine/data_tables.h>
#include <dangine/devtools.h>

#include <cmath>
#include <format>
#include <random>
#include <unordered_map>

namespace dangine {

namespace {
std::vector<SoundEvent>& bank() {
    static std::vector<SoundEvent> events;
    return events;
}
// Plays since start, per event id (kept across table edits), and in all.
std::unordered_map<std::string, int>& plays() {
    static std::unordered_map<std::string, int> counts;
    return counts;
}
int g_plays = 0;

std::vector<std::string> splitFiles(const std::string& text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find(';', start), text.size());
        std::string part = text.substr(start, end - start);
        const auto first = part.find_first_not_of(" \t"), last = part.find_last_not_of(" \t");
        if (first != std::string::npos) out.push_back(part.substr(first, last - first + 1));
        start = end + 1;
    }
    return out;
}

void read(const DataTable& t) {
    std::vector<SoundEvent>& out = bank();
    out.clear();
    for (int row = 0; row < t.rowCount(); ++row) {
        SoundEvent e;
        e.id = t.id(row);
        e.files = splitFiles(t.getString(row, "files"));
        e.bus = busFromName(t.getString(row, "bus", "sfx")).value_or(Bus::Sfx);
        e.volumeDb = t.getFloat(row, "volume_db", 0.0f);
        e.pitch = t.getFloat(row, "pitch", 1.0f);
        e.pitchJitter = t.getFloat(row, "pitch_jitter", 0.0f);
        e.minDistance = t.getFloat(row, "min_distance", 10.0f);
        e.maxDistance = t.getFloat(row, "max_distance", 0.0f);
        out.push_back(std::move(e));
    }
}

// Subscribed on first use, once the game has said where its assets are.
void track() {
    static const bool tracked = [] {
        onDataTableChanged("sounds", read);
        return true;
    }();
    (void)tracked;
}

std::mt19937& rng() {
    static std::mt19937 r{std::random_device{}()};
    return r;
}
} // namespace

float dbToVolume(float db) { return std::pow(10.0f, db / 20.0f); }

const std::vector<SoundEvent>& soundEvents() {
    track();
    return bank();
}

const SoundEvent* findSoundEvent(std::string_view id) {
    for (const SoundEvent& e : soundEvents())
        if (e.id == id) return &e;
    return nullptr;
}

PlayParams soundEventParams(const SoundEvent& event, std::optional<glm::vec3> at, float volumeDb, std::string& file) {
    file.clear();
    if (!event.files.empty()) {
        std::uniform_int_distribution<std::size_t> pick(0, event.files.size() - 1);
        file = event.files[pick(rng())];
    }
    PlayParams p;
    p.bus = event.bus;
    p.volume = dbToVolume(event.volumeDb + volumeDb);
    p.pitch = event.pitch;
    if (event.pitchJitter > 0.0f) p.pitch += std::uniform_real_distribution<float>(0.0f, event.pitchJitter)(rng()); // base + randf() * jitter
    p.position = at;
    p.minDistance = event.minDistance;
    p.maxDistance = event.maxDistance;
    return p;
}

VoiceId playSoundEvent(std::string_view id, std::optional<glm::vec3> at, float volumeDb) {
    const SoundEvent* e = findSoundEvent(id);
    if (!e) return 0;
    std::string file;
    const PlayParams p = soundEventParams(*e, at, volumeDb, file);
    ++plays()[e->id], ++g_plays; // an event without files counts too: its trigger fired
    return file.empty() ? 0 : audio().play(file, p);
}

void registerSoundEvents() {
    watch("snd_emitters", [] { return static_cast<double>(soundEmittersPlaying()); }, "audio: SoundEmitters whose sound plays now");
    watch("snd_events_played", [] { return static_cast<double>(g_plays); }, "audio: sound events played since start (snd_events: per event)");
    Console& con = console();
    con.addCommand("snd_events", "snd_events [filter]: the sound events (assets/data/sounds.csv)", [](const Console::Args& a, std::string& out) {
        for (const SoundEvent& e : soundEvents()) {
            if (a.size() > 1 && e.id.find(a[1]) == std::string::npos) continue;
            const auto n = plays().find(e.id);
            out += std::format("{}  {}  {:+.1f} dB  pitch {:.2f}+{:.2f}  {} file(s)  played {}\n", e.id, busName(e.bus), e.volumeDb, e.pitch, e.pitchJitter,
                               e.files.size(), n == plays().end() ? 0 : n->second);
        }
    });
    con.addCommand("snd_event", "snd_event <id> [x y z]: play a sound event (2D, or 3D at x y z); prints its voice", [](const Console::Args& a, std::string& out) {
        if (a.size() < 2) return void(out += "usage: snd_event <id> [x y z]\n");
        std::optional<glm::vec3> at;
        if (a.size() >= 5) {
            try {
                at = glm::vec3(std::stof(a[2]), std::stof(a[3]), std::stof(a[4]));
            } catch (const std::exception&) {
                return void(out += "x y z: numbers\n");
            }
        }
        if (!findSoundEvent(a[1])) return void(out += std::format("no sound event '{}' (snd_events)\n", a[1]));
        const VoiceId id = playSoundEvent(a[1], at);
        out += id ? std::format("voice {}\n", id) : std::string("not played (no files, or none found: snd_list)\n");
    });
}

} // namespace dangine
