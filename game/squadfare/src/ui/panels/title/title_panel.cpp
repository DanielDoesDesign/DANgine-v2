#include "ui/panels/title/title_panel.h"

#include <dangine/console.h>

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

std::unique_ptr<Mediator> titleMediator(std::function<void()> start) { return std::make_unique<TitleMediator>(std::move(start)); }

} // namespace squadfare
