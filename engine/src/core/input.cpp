#include "core/input_impl.h"

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>

namespace dangine {

void InputImpl::beginFrame() {
    previous_ = current_;
    mouseDelta_ = glm::vec2(0.0f);
}

void InputImpl::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_MOUSE_MOTION && captured_) {
        mouseDelta_ += glm::vec2(e.motion.xrel, e.motion.yrel);
    } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        setMouseCaptured(false);
    }
}

void InputImpl::endEvents(bool keyboardBlocked) {
    int count = 0;
    const bool* state = SDL_GetKeyboardState(&count);
    for (std::size_t i = 0; i < kKeys; ++i) {
        current_[i] = !keyboardBlocked && static_cast<int>(i) < count && state[i];
    }
}

bool InputImpl::down(Key key) const {
    const auto i = static_cast<std::size_t>(key);
    return i < kKeys && current_[i];
}

bool InputImpl::pressed(Key key) const {
    const auto i = static_cast<std::size_t>(key);
    return i < kKeys && current_[i] && !previous_[i];
}

void InputImpl::setMouseCaptured(bool captured) {
    if (window_ && captured != captured_) {
        SDL_SetWindowRelativeMouseMode(window_, captured);
    }
    captured_ = captured;
}

InputImpl& inputImpl() {
    static InputImpl instance;
    return instance;
}

Input& input() { return inputImpl(); }

} // namespace dangine
