// The service locator (services.h) and the audio service (audio.h) on its core backends.
#include <dangine/audio.h>
#include <dangine/cvar.h>
#include <dangine/files.h>
#include <dangine/services.h>

#include "audio/audio_backends.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <string>
#include <vector>

using namespace dangine;

namespace {
// A made-up service, so the locator's tests don't touch the engine's.
struct Greeter : Service {
    static constexpr const char* kServiceName = "greeter";
    static constexpr const char* kDefaultBackend = "plain";
    static std::unique_ptr<Greeter> makeNull() { return std::make_unique<Greeter>(); }
    virtual std::string greet() const { return ""; }
    void takeOver(Service& previous) override { carried = static_cast<Greeter&>(previous).carried; }
    bool start() override { return startable; }
    void stop() override { log().push_back("stop " + backend()); }
    void update(float dt) override { ticks += dt; }
    static std::vector<std::string>& log() {
        static std::vector<std::string> l;
        return l;
    }
    int carried = 0;
    float ticks = 0.0f;
    bool startable = true;
};
struct Plain : Greeter {
    std::string greet() const override { return "hello"; }
};
struct Loud : Greeter {
    std::string greet() const override { return "HELLO"; }
};
struct Broken : Greeter {
    Broken() { startable = false; }
};

// The game's sounds as the library, for the length of a test.
struct SquadfareAssets {
    std::filesystem::path before = sourceAssets();
    SquadfareAssets() {
        setSourceAssets(std::filesystem::path(DANGINE_SOURCE_DIR) / "game/squadfare/assets");
        refreshAudioAssets();
    }
    ~SquadfareAssets() {
        setSourceAssets(before);
        refreshAudioAssets();
    }
};
} // namespace

TEST_CASE("services: get starts the default backend, use swaps with a hand-over, stopAll stops in reverse") {
    Services s;
    s.registerBackend<Greeter>("plain", [] { return std::make_unique<Plain>(); });
    s.registerBackend<Greeter>("loud", [] { return std::make_unique<Loud>(); });
    s.registerBackend<Greeter>("broken", [] { return std::make_unique<Broken>(); });
    CHECK_FALSE(s.running<Greeter>());
    CHECK(s.get<Greeter>().greet() == "hello");
    CHECK(s.get<Greeter>().backend() == "plain");
    s.get<Greeter>().carried = 7;
    s.update(0.5f);
    CHECK(s.get<Greeter>().ticks == doctest::Approx(0.5f));
    Greeter::log().clear();
    CHECK(s.use<Greeter>("loud"));
    CHECK(s.get<Greeter>().greet() == "HELLO");
    CHECK(s.get<Greeter>().carried == 7); // handed over
    CHECK(Greeter::log() == std::vector<std::string>{"stop plain"});
    CHECK_FALSE(s.use<Greeter>("broken")); // would not start: the running one stays
    CHECK_FALSE(s.use<Greeter>("nothing"));
    CHECK(s.get<Greeter>().backend() == "loud");
    CHECK(s.use<Greeter>("null")); // always there
    CHECK(s.get<Greeter>().greet().empty());
    CHECK(s.backends<Greeter>().size() == 3);
    Greeter::log().clear();
    s.stopAll();
    CHECK(Greeter::log() == std::vector<std::string>{"stop null"});
    CHECK_FALSE(s.running<Greeter>());
}

TEST_CASE("audio: WAV headers give a length; the library lists the game's sounds and music") {
    SquadfareAssets assets;
    float length = 0.0f;
    int channels = 0, rate = 0;
    REQUIRE(readWavInfo((sourceAssets() / "sounds/disc_shoot.wav").string(), length, channels, rate));
    CHECK(length > 0.05f);
    CHECK(length < 10.0f);
    CHECK(rate > 0);
    const AudioAsset* a = findAudioAsset("disc_shoot"); // by its stem
    REQUIRE(a);
    CHECK(a->name == "sounds/disc_shoot.wav");
    CHECK_FALSE(a->music);
    CHECK(a->length == doctest::Approx(length));
    CHECK(findAudioAsset("sounds/disc_shoot.wav") == a);
    CHECK_FALSE(findAudioAsset("no_such_sound"));
}

TEST_CASE("audio: the simulated backend plays voices to their end, loops, fades music, keeps buses on a swap") {
    SquadfareAssets assets;
    std::unique_ptr<AudioService> sim = makeSimulatedAudio();
    const AudioAsset* shot = findAudioAsset("disc_shoot");
    REQUIRE(shot);
    CHECK(sim->play("no_such_sound") == 0);
    const VoiceId once = sim->play("disc_shoot");
    const VoiceId looped = sim->play("disc_shoot", {.bus = Bus::Ui, .pitch = 2.0f, .loop = true});
    CHECK(once != 0);
    CHECK(sim->voices().size() == 2);
    sim->update(shot->length * 0.75f); // the looped one at 2x has gone round once
    CHECK(sim->voices().size() == 2);
    sim->update(shot->length * 0.5f);
    REQUIRE(sim->voices().size() == 1);
    CHECK(sim->voices()[0].id == looped);
    CHECK(sim->voices()[0].time < shot->length);
    sim->stop(looped);
    CHECK(sim->voices().empty());

    sim->playMusic("disc_shoot", 0.1f, true);
    CHECK(sim->music().fade == doctest::Approx(0.0f));
    sim->update(0.05f);
    CHECK(sim->music().fade == doctest::Approx(0.5f));
    sim->update(0.05f);
    CHECK(sim->music().fade == doctest::Approx(1.0f));

    sim->setBusVolume(Bus::Music, 0.25f);
    sim->setBusMuted(Bus::Sfx, true);
    CHECK(sim->heardVolume(Bus::Music) == doctest::Approx(0.25f));
    CHECK(sim->heardVolume(Bus::Sfx) == 0.0f);
    std::unique_ptr<AudioService> next = makeSimulatedAudio();
    next->takeOver(*sim);
    CHECK(next->busVolume(Bus::Music) == doctest::Approx(0.25f));
    CHECK(next->busMuted(Bus::Sfx));
    CHECK(next->music().track == "sounds/disc_shoot.wav"); // the music carries on
    CHECK(next->music().position == doctest::Approx(sim->music().position));

    next->stopMusic(0.0f);
    CHECK(next->music().track.empty());
    CHECK(AudioService::makeNull()->play("disc_shoot") == 0);
}

TEST_CASE("audio mixes: the game's follows its cvars, a tool's is apart, the buses play the active one") {
    registerAudio();
    cvars().set("snd_backend", "simulated"); // tests make no sound
    cvars().set("snd_music", "0.5");
    syncAudioSettings();
    CHECK(activeMix() == kGameMix);
    CHECK(mix(kGameMix).volume[static_cast<int>(Bus::Music)] == doctest::Approx(0.5f));
    CHECK(audio().busVolume(Bus::Music) == doctest::Approx(0.5f));

    Mix& tool = mix("regression tool");
    CHECK(tool.volume[static_cast<int>(Bus::Music)] == 1.0f); // a new mix: every bus at 1
    tool.volume[static_cast<int>(Bus::Music)] = 0.2f;
    tool.muted[static_cast<int>(Bus::Sfx)] = true;
    useMix("regression tool");
    syncAudioSettings();
    CHECK(audio().busVolume(Bus::Music) == doctest::Approx(0.2f));
    CHECK(audio().busMuted(Bus::Sfx));
    cvars().set("snd_music", "0.75"); // the game's changes while the tool's plays
    syncAudioSettings();
    CHECK(audio().busVolume(Bus::Music) == doctest::Approx(0.2f));

    useMix(kGameMix);
    syncAudioSettings();
    CHECK(audio().busVolume(Bus::Music) == doctest::Approx(0.75f));
    CHECK_FALSE(audio().busMuted(Bus::Sfx));
    CHECK(mix("regression tool").volume[static_cast<int>(Bus::Music)] == doctest::Approx(0.2f));
    cvars().set("snd_music", "1");
    syncAudioSettings();
    services().stopAll();
}
