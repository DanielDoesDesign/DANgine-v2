#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/scene.h>
#include <dangine/scene_machine.h>

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace dangine;

namespace {
std::vector<std::string> g_log;

// Logs its life; counts its own updates (a context it owns, as a level would own its grids).
class LoggedState : public SceneState {
public:
    explicit LoggedState(std::string name) : name_(std::move(name)) {}
    ~LoggedState() override { g_log.push_back("destroy " + name_); }
    void enter(Scene&) override { g_log.push_back("enter " + name_); }
    void exit(Scene&) override { g_log.push_back("exit " + name_); }
    void update(Scene&, float) override {
        ++ticks;
        g_log.push_back("update " + name_);
    }
    int ticks = 0;

private:
    std::string name_;
};

// For add<T>: T's default constructor is the factory.
class LoggedStateDefault final : public LoggedState {
public:
    LoggedStateDefault() : LoggedState("intro") {}
};

// level, paused (over, no scene of its own) and menu.
struct Fixture {
    SceneMachine m;
    Fixture() {
        g_log.clear();
        for (const char* name : {"menu", "level", "paused"}) {
            const std::string n = name;
            m.add({.name = n, .over = n == "paused", .ownsScene = n != "paused", .make = [n] { return std::make_unique<LoggedState>(n); }});
        }
        m.allow("menu", {"level"});
        m.allow("level", {"paused", "menu"});
        m.allow("paused", {"level", "menu"});
    }
    void to(const char* name) {
        REQUIRE(m.go(name));
        REQUIRE(m.apply());
    }
};
} // namespace

TEST_CASE("scene machine: nothing runs until a transition is applied, and then the state owns a scene") {
    Fixture f;
    CHECK(f.m.current().empty());
    CHECK(f.m.currentScene() == nullptr);
    CHECK(f.m.currentState() == nullptr);
    REQUIRE(f.m.go("menu"));
    CHECK(f.m.current().empty()); // asked, not applied: between frames only
    CHECK(f.m.pending() == "menu");
    CHECK(f.m.apply());
    CHECK(f.m.current() == "menu");
    CHECK(f.m.currentScene() != nullptr);
    CHECK_FALSE(f.m.apply()); // nothing more asked
    CHECK(g_log == std::vector<std::string>{"enter menu"});
}

TEST_CASE("scene machine: unknown and disallowed transitions are refused") {
    Fixture f;
    CHECK_FALSE(f.m.go("nowhere"));
    f.to("menu");
    CHECK_FALSE(f.m.go("paused")); // the menu lists only level
    CHECK(f.m.pending().empty());
    CHECK(f.m.go("level"));
    CHECK_FALSE(f.m.add({.name = "nothing"})); // no factory
}

TEST_CASE("scene machine: going on destroys the old state and frees its scene; a new entry is fresh") {
    Fixture f;
    f.to("menu");
    f.m.currentScene()->registry.create(); // something in it
    f.to("level");
    CHECK(f.m.running() == std::vector<std::string>{"level"});
    f.to("menu");
    CHECK(f.m.currentScene()->registry.entities().empty()); // the menu rebuilt, not kept
    CHECK(g_log == std::vector<std::string>{"enter menu", "exit menu", "destroy menu", "enter level", "exit level", "destroy level", "enter menu"});
}

TEST_CASE("scene machine: paused sits over the level, freezes it, works on its scene, and resumes it as it was") {
    Fixture f;
    f.to("menu");
    f.to("level");
    f.m.update(1.0f / 60.0f);
    auto* level = dynamic_cast<LoggedState*>(f.m.currentState());
    REQUIRE(level);
    Scene* levelScene = f.m.currentScene();
    const EntityId kept = levelScene->registry.create();
    g_log.clear();

    f.to("paused");
    CHECK(f.m.running() == std::vector<std::string>{"level", "paused"});
    CHECK(f.m.currentScene() == levelScene); // paused owns none: the level's
    f.m.update(1.0f / 60.0f);
    CHECK(g_log == std::vector<std::string>{"enter paused", "update paused"}); // the level not updated

    f.to("level");
    CHECK(f.m.running() == std::vector<std::string>{"level"});
    CHECK(f.m.currentState() == level); // the same object, its context kept
    CHECK(level->ticks == 1);
    CHECK(f.m.currentScene() == levelScene);
    CHECK(levelScene->registry.alive(kept));
    CHECK(g_log == std::vector<std::string>{"enter paused", "update paused", "exit paused", "destroy paused"}); // not entered again
}

TEST_CASE("scene machine: from paused to the menu leaves both, top first") {
    Fixture f;
    f.to("menu");
    f.to("level");
    f.to("paused");
    g_log.clear();
    f.to("menu");
    CHECK(f.m.running() == std::vector<std::string>{"menu"});
    CHECK(g_log == std::vector<std::string>{"exit paused", "destroy paused", "exit level", "destroy level", "enter menu"});
}

TEST_CASE("scene machine: prepare runs on each new scene before enter; the machine's end exits every state") {
    g_log.clear();
    {
        SceneMachine m;
        m.prepare = [](Scene&) { g_log.push_back("prepare"); };
        m.add<LoggedStateDefault>({.name = "intro"});
        m.go("intro");
        m.apply();
    }
    CHECK(g_log == std::vector<std::string>{"prepare", "enter intro", "exit intro", "destroy intro"});
}

namespace {
// An overlay that lets play go on beneath it (v1's filter: update returns true).
class PassingOverlay final : public LoggedState {
public:
    PassingOverlay() : LoggedState("overlay") {}
    bool updatesBelow() const override { return true; }
};
} // namespace

TEST_CASE("scene machine: updates go down from the top while each state lets them through (v1's filter)") {
    Fixture f;
    f.m.add({.name = "overlay", .over = true, .ownsScene = false, .make = [] { return std::make_unique<PassingOverlay>(); }});
    f.m.allow("level", {"paused", "menu", "overlay"});
    f.to("menu");
    f.to("level");
    f.to("overlay");
    g_log.clear();
    f.m.update(1.0f / 60.0f);
    CHECK(g_log == std::vector<std::string>{"update overlay", "update level"}); // top first, then through
}

namespace {
// Registers a command and a watch that reach it, as a level state does.
class RegisteringState final : public SceneState {
public:
    void enter(Scene&) override {
        console().addCommand("test_state_cmd", "test", [this](const Console::Args&, std::string& out) { out += std::to_string(value); });
        watch("test_state_watch", [this] { return static_cast<double>(value); });
    }
    int value = 7;
};
bool hasCommand(std::string_view name) {
    for (const auto& [n, help] : console().commandList())
        if (n == name) return true;
    return false;
}
} // namespace

TEST_CASE("scene machine: what a state's enter registers goes when the state is left") {
    SceneMachine m;
    m.add<RegisteringState>({.name = "level"});
    m.add<LoggedStateDefault>({.name = "menu"});
    m.go("level");
    m.apply();
    CHECK(hasCommand("test_state_cmd"));
    CHECK(console().exec("test_state_cmd") == "7");
    m.go("menu");
    m.apply();
    CHECK_FALSE(hasCommand("test_state_cmd")); // (its watch goes the same way: RegistrationScope::undo)
}
