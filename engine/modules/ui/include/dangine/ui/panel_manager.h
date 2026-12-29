#pragma once
// The game's UI on RmlUi (docs/engine/ui.md): panels, their mediators and the panel manager.
//
// - A panel is a RmlUi document: assets/ui/panels/<name>.rml (with its own .rcss beside it), styled
//   by the current theme (assets/ui/themes/<theme>.rcss, put in front of the panel's own styles).
// - A Mediator per open panel (the game's C++, one folder per panel): opening the panel makes it,
//   closing destroys it. The panel's elements report to it by id (clicks, changes); it edits its
//   document, calls the game, closes, or asks the manager to open another panel by name. The same
//   panel open twice has two mediators.
// - The PanelManager: the stack of open panels (the top one gets the keys) and the mediator between
//   panels. Each owns a RmlUi context.
//
//   class TitleMediator : public Mediator { void onEvent(const Event& e) override { if (e.id == "quit") ... } };
//   manager.define("title", [] { return std::make_unique<TitleMediator>(); }); // panels/title.rml
//   manager.open("title");  ...each frame, in the state's render:  manager.frame(r.hud(), canvas);
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/RenderInterface.h>

#include <dangine/renderer.h>
#include <dangine/ui/ui_sounds.h>

#include <glm/vec2.hpp>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {
class Renderer;
}

namespace dangine::ui {

class PanelManager;

// What the player did to an element, by the id of the element hit (or its nearest parent with one).
struct Event {
    enum class Type { Clicked, Changed };
    Type type = Type::Clicked;
    int panel = -1;
    std::string id;
    std::string value; // Changed: the form control's value
};

// The frame's input as the UI reads it, on the canvas (the manager fills it from dangine::input()).
struct FrameInput {
    glm::vec2 pointer{-1.0f}; // canvas pixels; negative: none (captured, outside)
    bool pointerDown = false; // the left button held
    bool clicked = false;     // it went down this frame
    bool up = false, down = false, left = false, right = false; // navigation keys pressed this frame
    bool accept = false;      // Enter: clicks the focused element
    bool tab = false;
};

class Mediator {
public:
    virtual ~Mediator() = default;
    // The document is loaded (also after a reload or a theme change): fill it from the game.
    virtual void onOpen() {}
    virtual void onEvent(const Event& event) = 0;
    // Each frame before the events (a HUD shows the game's values): edit the document here.
    virtual void onFrame() {}
    // Escape on its panel (the top one): true when taken. Default: no.
    virtual bool onBack() { return false; }

protected:
    Rml::ElementDocument* document();
    Rml::Element* element(std::string_view id); // null when the document has none
    void setText(std::string_view id, std::string_view text); // an element's contents, as plain text
    void close();                                              // after this event
    PanelManager& manager();                                   // to open another panel by name

private:
    friend class PanelManager;
    PanelManager* manager_ = nullptr;
    int id_ = -1;
};

class PanelManager : public Rml::EventListener {
public:
    // `render`: the RmlUi render interface for its context (null: the engine's, on the renderer's UI
    // layer; the studio's UI preview draws into an ImGui window instead).
    explicit PanelManager(Rml::RenderInterface* render = nullptr);
    ~PanelManager() override;
    PanelManager(const PanelManager&) = delete;
    PanelManager& operator=(const PanelManager&) = delete;

    // A panel it can open by name: its document is panels/<name>.rml.
    void define(std::string name, std::function<std::unique_ptr<Mediator>()> make);
    // Opens a defined panel on top; its id, or -1 if `name` is not defined or its document fails.
    int open(std::string_view name);
    void close(int id);
    void closeAll();
    bool empty() const;
    std::string top() const; // the top panel's name ("" none)
    bool isOpen(std::string_view name) const;
    Rml::ElementDocument* document(int id);

    // High resolution: the panels are laid out and their text drawn at the window's pixels, not the
    // canvas's (a small modern font stays sharp on a low-resolution screen layer). Their RCSS sizes in
    // `dp` stay canvas pixels (1dp = one canvas pixel); `px` become window pixels.
    void setHighResolution(bool on) { highRes_ = on; }

    // Reads every open panel's files again (and the theme): an edited .rml shows at once.
    void reload();

    // The frame, from a state's render: reads dangine::input() onto `canvas` (the target canvas's
    // size), hands the input to RmlUi (keys to the top panel), the events to the mediators, then draws
    // the open panels in order on `target` (a 2D stage's canvas: Renderer::hud() or pixel2d()).
    void frame(const Canvas2D& target, glm::vec2 canvas);
    void frame(const Canvas2D& target, glm::vec2 canvas, const FrameInput& input);
    // Without drawing (tests): input, then the events.
    void update(glm::vec2 canvas, const FrameInput& input);
    // Hands the queued events to their mediators (frame does; tests that click elements directly).
    void dispatchPending();
    // The pointer is over an element of an open panel (not only a panel's empty, full-screen body):
    // a click there is the UI's, not the game's (a HUD over play).
    bool pointerOverPanel() const;
    // Clicks the element with this id in its open panels, top first (the console's ui_click, tests):
    // its sounds and its mediator's event, at once. False when none has it.
    bool clickElement(std::string_view id);
    // Escape: the top panel's mediator first; true when taken.
    bool back();

    // Each open panel, its focused element and its elements with an id (text, box in canvas pixels), for ui_panels.
    std::string describe() const;

    void ProcessEvent(Rml::Event& event) override;

private:
    struct Open {
        int id;
        std::string name;
        Rml::ElementDocument* doc = nullptr;
        std::unique_ptr<Mediator> mediator;
        bool closing = false;
    };
    Open* find(int id);
    Open* topOpen();
    bool load(Open& o); // (re)loads its document with the theme in front
    void focusFirst(Open& o);
    void sweep();       // removes the panels closed during dispatch
    void sound(UiSound s) const; // ui_sounds.h, unless this manager is silent
    bool ownsDocument(const Rml::ElementDocument* doc) const;

    std::string contextName_;
    Rml::Context* context_ = nullptr;
    std::string theme_; // the theme the documents were loaded with
    std::vector<std::pair<std::string, std::function<std::unique_ptr<Mediator>()>>> defined_;
    std::vector<Open> open_;
    std::vector<Event> pending_;
    int nextId_ = 1;
    bool wasDown_ = false;
    bool highRes_ = false;
    float density_ = 1.0f;                // window pixels per canvas pixel while high resolution
    bool sounds_ = true;                  // the UI sounds (ui_sounds.h); the studio's preview has none
    Rml::Element* hovered_ = nullptr;     // the button under the pointer last update (ui_hover on a new one)
    Rml::Element* focused_ = nullptr;     // the focused element last update
};

} // namespace dangine::ui
