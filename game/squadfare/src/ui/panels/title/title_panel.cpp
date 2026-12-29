#include "ui/panels/title/title_panel.h"

#include <dangine/console.h>

#include <utility>

namespace squadfare {

using namespace dangine::ui;

namespace {

class TitleMediator final : public Mediator {
public:
    TitleMediator(std::function<void()> start, std::function<void()> options) : start_(std::move(start)), options_(std::move(options)) {}
    void onEvent(const Event& e) override {
        if (e.type != Event::Type::Clicked) return;
        if (e.id == "start" && start_) start_();               // SceneRouter.go_to_game
        else if (e.id == "options" && options_) options_();    // the settings (main_menu.gd's handler is `pass`)
        else if (e.id == "quit") dangine::console().exec("quit"); // get_tree().quit()
    }

private:
    std::function<void()> start_, options_;
};

} // namespace

std::unique_ptr<Mediator> titleMediator(std::function<void()> start, std::function<void()> options) {
    return std::make_unique<TitleMediator>(std::move(start), std::move(options));
}

} // namespace squadfare
