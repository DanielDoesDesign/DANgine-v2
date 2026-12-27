#pragma once
// The mediators and the panel manager (docs/engine/ui.md; docs/design/UI.md).
//
// - A Mediator per open panel: opening the panel makes it, closing destroys it. The panel's widgets
//   report only to it (by id), never to each other nor to game code; it edits its panel (then
//   changed()) and calls the game. The same panel open twice has two mediators.
// - The PanelManager: the stack of open panels (the top one gets the input), and the mediator between
//   panels: a panel asks it to open another by name, never reaching it directly. It owns the scene's
//   backend and theme.
//
//   class TitleMediator : public Mediator { void onEvent(const Event& e) override { if (e.id == "quit") ... } };
//   manager.define("title", [] { return Opened{titlePanel(), std::make_unique<TitleMediator>()}; });
//   manager.open("title");  ...each frame, in the state's render:  manager.frame(r, canvas);
#include <dangine/ui/backend.h>

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dangine::ui {

class PanelManager;

class Mediator {
public:
    virtual ~Mediator() = default;
    virtual void onEvent(const Event& event) = 0;
    // Escape on its panel (the top one): true when taken. Default: no.
    virtual bool onBack() { return false; }

protected:
    Panel& panel();           // its panel, to edit; then changed()
    void changed();           // the backend rebuilds the panel
    void close();             // after this event
    PanelManager& manager();  // to open another panel by name

private:
    friend class PanelManager;
    PanelManager* manager_ = nullptr;
    int id_ = -1;
};

// A panel ready to open, and its mediator.
struct Opened {
    Panel panel;
    std::unique_ptr<Mediator> mediator;
};

class PanelManager {
public:
    PanelManager() = default;
    ~PanelManager();
    PanelManager(const PanelManager&) = delete;
    PanelManager& operator=(const PanelManager&) = delete;

    // The backend the panels are built on (the scene's pick); the open panels move onto a new one.
    void setBackend(std::unique_ptr<Backend> backend);
    Backend* backend() const { return backend_.get(); }
    void setTheme(const Theme& theme);
    const Theme& theme() const { return theme_; }

    // A panel it can open by name (one panel asks for another: "settings" from the pause menu).
    void define(std::string name, std::function<Opened()> make);
    // Opens a defined panel on top; its id, or -1 if `name` is not defined.
    int open(std::string_view name);
    int open(Opened opened);
    void close(int id);
    void closeAll();

    bool empty() const { return open_.empty(); }
    std::string top() const;                // the top panel's name ("" none)
    bool isOpen(std::string_view name) const;
    Panel* panel(int id);
    void changed(int id); // the panel's model changed: rebuilt by the backend

    // The frame, from a state's render: reads dangine::input() onto `canvas`, runs the backend (the
    // top panel gets the input), hands the events to the mediators, then closes what they closed.
    void frame(Renderer& r, glm::vec2 canvas);
    // The same with input given (tests, a state's own mapping).
    void frame(Renderer& r, glm::vec2 canvas, const FrameInput& input);
    // Hands events to their panels' mediators (the backend's, or a test's).
    void dispatch(const std::vector<Event>& events);
    // Escape: the top panel's mediator first; true when taken.
    bool back();

private:
    struct Open {
        int id;
        Panel panel;
        std::unique_ptr<Mediator> mediator;
        bool closing = false;
    };
    Open* find(int id);
    void sweep(); // removes the panels closed during dispatch

    std::unique_ptr<Backend> backend_;
    Theme theme_;
    std::vector<std::pair<std::string, std::function<Opened()>>> defined_;
    std::vector<Open> open_;
    int nextId_ = 1;
};

} // namespace dangine::ui
