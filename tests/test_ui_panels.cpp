// dangine_ui on RmlUi (docs/engine/ui.md): panels loaded from .rml files, their mediators, the panel
// manager. No drawing: documents are loaded and their elements clicked directly.
#include <dangine/ui/panel_manager.h>
#include <dangine/ui/ui.h>

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace dangine::ui;

namespace {

// A UI folder under the working folder (the UI root must be relative): two panels and a theme.
const std::string& uiFolder() {
    static const std::string root = [] {
        const std::filesystem::path dir = "dangine_ui_test";
        std::filesystem::create_directories(dir / "panels");
        std::filesystem::create_directories(dir / "themes");
        std::ofstream(dir / "themes" / "plain.rcss") << "body { display: block; } div, p { display: block; }\n";
        std::ofstream(dir / "panels" / "title.rml")
            << "<rml><head><title>title</title></head><body>"
               "<p id=\"heading\">old</p><div id=\"start\" class=\"btn\">START</div><div id=\"quit\" class=\"btn\" disabled>QUIT</div>"
               "<div id=\"box\"><p>inside</p></div></body></rml>";
        std::ofstream(dir / "panels" / "levels.rml") << "<rml><head><title>levels</title></head><body><div id=\"back\">BACK</div></body></rml>";
        return dir.generic_string();
    }();
    start(root);
    return root;
}

struct Log {
    std::vector<std::string> lines;
};

// START opens the level select by name; it fills its heading when opened.
class TitleMediator final : public Mediator {
public:
    explicit TitleMediator(Log& log) : log_(log) {}
    void onOpen() override { setText("heading", "PROJECT <SQUADFARE>"); }
    void onEvent(const Event& e) override {
        log_.lines.push_back(e.id);
        if (e.id == "start") manager().open("levels");
    }

private:
    Log& log_;
};

// BACK closes it; Escape is taken and closes it too.
class LevelsMediator final : public Mediator {
public:
    void onEvent(const Event& e) override {
        if (e.id == "back") close();
    }
    bool onBack() override {
        close();
        return true;
    }
};

void click(PanelManager& m, int panel, const char* id) {
    m.document(panel)->GetElementById(id)->Click();
    m.dispatchPending();
}

} // namespace

TEST_CASE("ui: panels open from their .rml by name, with the theme; unknown or missing ones do not") {
    uiFolder();
    Log log;
    PanelManager m;
    m.define("title", [&] { return std::make_unique<TitleMediator>(log); });
    m.define("nofile", [] { return std::unique_ptr<Mediator>(); });
    CHECK(m.empty());
    CHECK(m.open("unknown") == -1);
    CHECK(m.open("nofile") == -1); // defined, but no panels/nofile.rml
    const int id = m.open("title");
    REQUIRE(id > 0);
    CHECK(m.top() == "title");
    CHECK(m.isOpen("title"));
    CHECK(currentTheme() == "plain");
    // onOpen filled the heading, as text (escaped).
    CHECK(m.document(id)->GetElementById("heading")->GetInnerRML() == "PROJECT &lt;SQUADFARE&gt;");
    const std::string listing = m.describe();
    CHECK(listing.find("panel title") != std::string::npos);
    CHECK(listing.find("start: START") != std::string::npos);
    CHECK(listing.find("quit (disabled): QUIT") != std::string::npos);
}

TEST_CASE("ui: clicks reach the panel's mediator by element id; a mediator opens and closes panels") {
    uiFolder();
    Log log;
    PanelManager m;
    m.define("title", [&] { return std::make_unique<TitleMediator>(log); });
    m.define("levels", [] { return std::make_unique<LevelsMediator>(); });
    const int title = m.open("title");
    REQUIRE(title > 0);

    // A click inside an element without an id goes to the nearest parent that has one.
    m.document(title)->GetElementById("box")->GetFirstChild()->Click();
    m.dispatchPending();
    REQUIRE(log.lines.size() == 1);
    CHECK(log.lines[0] == "box");

    click(m, title, "quit"); // disabled: nothing
    CHECK(log.lines.size() == 1);

    click(m, title, "start"); // opens the level select on top
    CHECK(m.top() == "levels");
    CHECK(m.isOpen("title"));

    // Escape goes to the top panel's mediator: taken, it closes.
    CHECK(m.back());
    CHECK(m.top() == "title");
    CHECK_FALSE(m.back()); // the title does not take it

    m.closeAll();
    CHECK(m.empty());
}
