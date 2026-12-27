#include <dangine/ui/panel_manager.h>

#include <doctest/doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace dangine;
using namespace dangine::ui;

namespace {

// Records what it was shown; reports the events a test queues.
class FakeBackend final : public Backend {
public:
    std::string_view name() const override { return "fake"; }
    void setTheme(const Theme& t) override { theme = t.name; }
    void show(int id, const Panel& p) override { shown.push_back(id), lastShown = p; }
    void hide(int id) override { hidden.push_back(id); }
    void frame(Renderer&, glm::vec2, const FrameInput&, int focused, std::vector<Event>& events) override {
        lastFocused = focused;
        events.insert(events.end(), queued.begin(), queued.end());
        queued.clear();
    }
    std::vector<int> shown, hidden;
    std::vector<Event> queued;
    Panel lastShown;
    int lastFocused = -1;
    std::string theme;
};

// The title screen's mediator: START opens the level select by name, QUIT records, the toggle greys out QUIT.
struct Log {
    std::vector<std::string> lines;
};
class TitleMediator final : public Mediator {
public:
    explicit TitleMediator(Log& log) : log_(log) {}
    void onEvent(const Event& e) override {
        log_.lines.push_back(e.id);
        if (e.id == "start") manager().open("levels");
        if (e.id == "quit") close();
        if (e.id == "safe") {
            find(panel().root, "quit")->enabled = !e.on;
            changed();
        }
    }
    bool onBack() override { return false; }

private:
    Log& log_;
};
class LevelsMediator final : public Mediator {
public:
    void onEvent(const Event&) override {}
    bool onBack() override {
        close();
        return true;
    }
};

Panel titlePanel() {
    return {.name = "title", .root = column({label("PROJECT SQUADFARE", "title"), button("start", "START"), toggle("safe", "safe mode", false), button("quit", "QUIT")})};
}

} // namespace

TEST_CASE("ui panels: builders, find and interactive") {
    Panel p = titlePanel();
    REQUIRE(find(p.root, "start"));
    CHECK(find(p.root, "start")->kind == Kind::Button);
    CHECK(find(p.root, "missing") == nullptr);
    CHECK(interactive(*find(p.root, "quit")));
    find(p.root, "quit")->enabled = false;
    CHECK_FALSE(interactive(*find(p.root, "quit")));
    CHECK_FALSE(interactive(p.root.children[0])); // a label
}

TEST_CASE("ui panels: one mediator per open panel; panels open each other through the manager") {
    Log log;
    PanelManager m;
    auto backend = std::make_unique<FakeBackend>();
    FakeBackend* b = backend.get();
    m.setBackend(std::move(backend));
    m.define("title", [&] { return Opened{titlePanel(), std::make_unique<TitleMediator>(log)}; });
    m.define("levels", [] { return Opened{Panel{.name = "levels", .root = column({button("back", "BACK")})}, std::make_unique<LevelsMediator>()}; });
    CHECK(m.open("nothing") == -1);
    const int title = m.open("title");
    CHECK(m.top() == "title");
    CHECK(b->shown.back() == title);

    // The toggle's change goes into the model, and the mediator greys out QUIT: the backend rebuilds it.
    m.dispatch({{Event::Type::Changed, title, "safe", true}});
    CHECK(find(m.panel(title)->root, "safe")->on);
    CHECK_FALSE(find(m.panel(title)->root, "quit")->enabled);
    CHECK_FALSE(find(b->lastShown.root, "quit")->enabled);

    // START: the title's mediator asks the manager for "levels", which goes on top and gets the input.
    m.dispatch({{Event::Type::Clicked, title, "start"}});
    CHECK(m.top() == "levels");
    CHECK(m.isOpen("title"));
    // Escape: the levels panel's mediator takes it and closes its panel; the title is on top again.
    CHECK(m.back());
    CHECK(m.top() == "title");
    CHECK_FALSE(m.back()); // the title's does not take it

    // QUIT closes the title from inside its event; the backend is told.
    m.dispatch({{Event::Type::Clicked, title, "quit"}});
    m.closeAll();
    CHECK(m.empty());
    CHECK(std::find(b->hidden.begin(), b->hidden.end(), title) != b->hidden.end());
    CHECK(log.lines == std::vector<std::string>{"safe", "start", "quit"});
}

TEST_CASE("ui panels: a new backend gets the open panels; the theme goes to it") {
    PanelManager m;
    Theme t;
    t.name = "dan";
    m.setTheme(t);
    const int id = m.open(Opened{titlePanel(), nullptr});
    auto backend = std::make_unique<FakeBackend>();
    FakeBackend* b = backend.get();
    m.setBackend(std::move(backend));
    CHECK(b->theme == "dan");
    CHECK(b->shown == std::vector<int>{id});
    CHECK(makeBackend("draw") != nullptr); // built in
    CHECK(makeBackend("no such library") == nullptr);
}
