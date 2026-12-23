#pragma once
// SDL-backed implementation of the public Input interface.
#include <dangine/input.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <array>

namespace dangine {

class InputImpl final : public Input {
public:
    void attach(SDL_Window* window) { window_ = window; }
    void beginFrame();                     // before polling events
    void handleEvent(const SDL_Event& e);  // for every polled event
    void endEvents(bool keyboardBlocked);  // after polling; blocked = ImGui owns the keyboard

    bool down(Key key) const override;
    bool pressed(Key key) const override;
    glm::vec2 mouseDelta() const override { return mouseDelta_; }
    bool mouseCaptured() const override { return captured_; }
    void setMouseCaptured(bool captured) override;

private:
    static constexpr std::size_t kKeys = 512;
    SDL_Window* window_ = nullptr;
    std::array<bool, kKeys> current_{};
    std::array<bool, kKeys> previous_{};
    glm::vec2 mouseDelta_{0.0f};
    bool captured_ = false;
};

InputImpl& inputImpl();

} // namespace dangine
