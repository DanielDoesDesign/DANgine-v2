#include "ui/panels/title_panel.h"

#include <dangine/console.h>

#include <memory>
#include <utility>

namespace squadfare {

using namespace dangine::ui;

namespace {

class TitleMediator final : public Mediator {
public:
    explicit TitleMediator(std::function<void()> start) : start_(std::move(start)) {}
    void onEvent(const Event& e) override {
        if (e.type != Event::Type::Clicked) return;
        if (e.id == "start" && start_) start_();               // SceneRouter.go_to_game
        else if (e.id == "quit") dangine::console().exec("quit"); // get_tree().quit()
        // "options": main_menu.gd's handler is `pass`
    }

private:
    std::function<void()> start_;
};

} // namespace

Opened titlePanel(std::function<void()> start) {
    Panel p{.name = "title",
            .root = column({label("PROJECT SQUADFARE", "title"), label(" "), button("start", "START"), button("options", "OPTIONS"), button("quit", "QUIT")}),
            .frame = false};
    return {std::move(p), std::make_unique<TitleMediator>(std::move(start))};
}

} // namespace squadfare
