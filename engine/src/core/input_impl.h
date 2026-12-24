#pragma once
// SDL-backed implementation of the public Input interface.
#include <dangine/input.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_video.h>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

class InputImpl final : public Input {
public:
    void attach(SDL_Window* window) { window_ = window; }
    void beginFrame();                     // before polling events
    void handleEvent(const SDL_Event& e);  // for every polled event
    void endEvents(bool keyboardBlocked);  // after polling; blocked = ImGui owns the keyboard
    void afterUpdate();                    // after a game update: consumes one injected frame

    bool down(Key key) const override;
    bool pressed(Key key) const override;
    glm::vec2 mouseDelta() const override { return mouseDelta_ + injectedMouse_; }
    float mouseWheel() const override { return wheel_; }
    bool mouseCaptured() const override { return captured_; }
    void setMouseCaptured(bool captured) override;
    glm::vec2 pointer() const override { return captured_ ? glm::vec2(-1.0f) : pointer_; }
    bool pointerClicked() const override { return clicked_ && !captured_; }
    bool pointerDown(int button) const override;
    std::optional<Key> anyPressed() const override;
    void setPointer(glm::vec2 ui) { pointer_ = ui; } // engine: cursor mapped into UI pixels

    // Devtools: hold keys (SDL key names, e.g. "W", "Space", "Left Shift") for the next `frames`
    // game updates, and add a mouse delta to the next update. Counting game updates (not
    // rendered frames) makes injection exact with engine_pause / engine_step.
    // Returns unknown key names.
    std::vector<std::string> inject(const std::vector<std::string>& keys, int frames, glm::vec2 mouse);

private:
    static constexpr std::size_t kKeys = 512;
    SDL_Window* window_ = nullptr;
    std::array<bool, kKeys> current_{};
    std::array<bool, kKeys> previous_{};
    std::array<int, kKeys> injected_{}; // remaining frames per injected key
    glm::vec2 mouseDelta_{0.0f};
    glm::vec2 injectedMouse_{0.0f};
    float wheel_ = 0.0f;
    bool captured_ = false;
    glm::vec2 pointer_{-1.0f};
    bool clicked_ = false;
    // Mouse buttons held, from our own down/up events: only presses that begin while captured
    // count, and capture changes clear them (a release lost across a relative-mode switch must
    // not leave a button stuck down).
    std::uint32_t held_ = 0;
};

InputImpl& inputImpl();

} // namespace dangine
