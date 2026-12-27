#include "core/input_impl.h"

#include <imgui.h>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_mouse.h>

#include <utility>

namespace dangine {

void InputImpl::consumeEdges() {
    clicked_ = false;
    previous_ = current_;
    mouseDelta_ = glm::vec2(0.0f);
    wheel_ = 0.0f;
}

void InputImpl::refresh() {
    for (std::size_t i = 0; i < kKeys; ++i) current_[i] = real_[i] || injected_[i] > 0;
    if (freeCursor_ && !captured_) { // free-cursor play: injected pointer buttons are the mouse keys too
        for (std::size_t b = 0; b < buttonFrames_.size(); ++b) {
            if (buttonFrames_[b] > 0) current_[static_cast<std::size_t>(Key::MouseLeft) + b] = true;
        }
    }
}

void InputImpl::discardFrame() { consumeEdges(); }

void InputImpl::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_EVENT_MOUSE_MOTION && captured_) {
        mouseDelta_ += glm::vec2(e.motion.xrel, e.motion.yrel);
    } else if (e.type == SDL_EVENT_MOUSE_WHEEL) { // also over the free cursor (editor zoom)
        const float notches = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
        wheel_ += notches;
        eventWheel_ += notches;
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        if (captured_) {
            held_ |= SDL_BUTTON_MASK(e.button.button);
        } else {
            if (e.button.button == SDL_BUTTON_LEFT) clicked_ = true;
            const bool overUi = ImGui::GetCurrentContext() && ImGui::GetIO().WantCaptureMouse;
            if (freeCursor_ && pointer_.x >= 0.0f && !overUi) held_ |= SDL_BUTTON_MASK(e.button.button); // aimed at the game
        }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        held_ &= ~SDL_BUTTON_MASK(e.button.button);
    } else if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
        setMouseCaptured(false);
    }
}

void InputImpl::endEvents(bool keyboardBlocked) {
    frameWheel_ = std::exchange(eventWheel_, 0.0f);
    framePressed_.fill(false); // a new frame: the last one's drawing has seen its presses
    frameClicked_ = false;
    int count = 0;
    const bool* state = SDL_GetKeyboardState(&count);
    for (std::size_t i = 0; i < kKeys; ++i) real_[i] = !keyboardBlocked && static_cast<int>(i) < count && state[i];
    const std::uint32_t buttons = buttonsAreKeys() ? held_ : 0;
    real_[static_cast<std::size_t>(Key::MouseLeft)] = (buttons & SDL_BUTTON_LMASK) != 0;
    real_[static_cast<std::size_t>(Key::MouseRight)] = (buttons & SDL_BUTTON_RMASK) != 0;
    real_[static_cast<std::size_t>(Key::MouseMiddle)] = (buttons & SDL_BUTTON_MMASK) != 0;
    real_[static_cast<std::size_t>(Key::MouseX1)] = (buttons & SDL_BUTTON_X1MASK) != 0;
    real_[static_cast<std::size_t>(Key::MouseX2)] = (buttons & SDL_BUTTON_X2MASK) != 0;
    refresh();
}

void InputImpl::afterUpdate() {
    for (std::size_t i = 0; i < kKeys; ++i) framePressed_[i] = framePressed_[i] || (current_[i] && !previous_[i]); // for drawing
    frameClicked_ = frameClicked_ || clicked_ || injectedClick_;
    consumeEdges();
    for (int& frames : injected_) {
        if (frames > 0) --frames;
    }
    if (pointerFrames_ > 0) --pointerFrames_;
    for (int& frames : buttonFrames_) {
        if (frames > 0) --frames;
    }
    refresh(); // a second update in the same frame sees the injected keys (and buttons) that are left
    injectedMouse_ = glm::vec2(0.0f);
    injectedClick_ = false;
    injectedWheel_ = 0.0f;
}

bool InputImpl::pointerDown(int button) const {
    if (muted_) return false;
    static constexpr std::uint32_t kMasks[] = {SDL_BUTTON_LMASK, SDL_BUTTON_RMASK, SDL_BUTTON_MMASK};
    if (captured_ || button < 0 || button > 2) return false;
    if (buttonFrames_[static_cast<std::size_t>(button)] > 0) return true;
    return (SDL_GetMouseState(nullptr, nullptr) & kMasks[button]) != 0;
}

std::optional<Key> InputImpl::anyPressed() const {
    if (muted_) return std::nullopt;
    for (std::size_t i = 0; i < kKeys; ++i) {
        if ((current_[i] && !previous_[i]) || (drawing_ && framePressed_[i])) return static_cast<Key>(i);
    }
    return std::nullopt;
}

std::string keyName(Key key) {
    switch (key) {
    case Key::MouseLeft: return "Mouse 1";
    case Key::MouseRight: return "Mouse 2";
    case Key::MouseMiddle: return "Mouse 3";
    case Key::MouseX1: return "Mouse 4";
    case Key::MouseX2: return "Mouse 5";
    default: break;
    }
    const char* n = SDL_GetScancodeName(static_cast<SDL_Scancode>(key));
    return n && *n ? n : "?";
}

std::optional<Key> keyFromName(const std::string& name) {
    if (name == "Mouse 1") return Key::MouseLeft;
    if (name == "Mouse 2") return Key::MouseRight;
    if (name == "Mouse 3") return Key::MouseMiddle;
    if (name == "Mouse 4") return Key::MouseX1;
    if (name == "Mouse 5") return Key::MouseX2;
    const SDL_Scancode code = SDL_GetScancodeFromName(name.c_str());
    if (code == SDL_SCANCODE_UNKNOWN) return std::nullopt;
    return static_cast<Key>(code);
}

bool InputImpl::down(Key key) const {
    if (muted_) return false;
    const auto i = static_cast<std::size_t>(key);
    return i < kKeys && current_[i];
}

bool InputImpl::pressed(Key key) const {
    if (muted_) return false;
    const auto i = static_cast<std::size_t>(key);
    return i < kKeys && ((current_[i] && !previous_[i]) || (drawing_ && framePressed_[i]));
}

void InputImpl::setMouseCaptured(bool captured) {
    if (window_ && captured != captured_) {
        const bool area = captureArea_.w > 0 && captureArea_.h > 0;
        SDL_SetWindowMouseRect(window_, captured && area ? &captureArea_ : nullptr); // held inside the game's area
        SDL_SetWindowRelativeMouseMode(window_, captured);
        if (!captured && area) // let go at the middle of the game's area
            SDL_WarpMouseInWindow(window_, captureArea_.x + captureArea_.w * 0.5f, captureArea_.y + captureArea_.h * 0.5f);
        held_ = 0;
        if (captured) { // a button held as capture starts (hold right click to look) is held, but not a fresh press
            held_ = SDL_GetMouseState(nullptr, nullptr) & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK | SDL_BUTTON_MMASK | SDL_BUTTON_X1MASK | SDL_BUTTON_X2MASK);
            for (const auto& [k, mask] : {std::pair{Key::MouseLeft, SDL_BUTTON_LMASK}, std::pair{Key::MouseRight, SDL_BUTTON_RMASK},
                                          std::pair{Key::MouseMiddle, SDL_BUTTON_MMASK}, std::pair{Key::MouseX1, SDL_BUTTON_X1MASK},
                                          std::pair{Key::MouseX2, SDL_BUTTON_X2MASK}}) {
                const auto i = static_cast<std::size_t>(k);
                current_[i] = previous_[i] = (held_ & mask) != 0 || injected_[i] > 0; // no pressed() edge: the capturing click is not an attack
            }
        }
    }
    captured_ = captured;
}

void InputImpl::setFreeCursor(bool on) {
    if (on == freeCursor_) return;
    freeCursor_ = on;
    if (!captured_) held_ = 0; // no button left down across the switch
    if (on) setMouseCaptured(false);
}

void InputImpl::setCaptureArea(const SDL_Rect& area) {
    if (area.x == captureArea_.x && area.y == captureArea_.y && area.w == captureArea_.w && area.h == captureArea_.h) return;
    captureArea_ = area;
    if (window_ && captured_) SDL_SetWindowMouseRect(window_, area.w > 0 && area.h > 0 ? &captureArea_ : nullptr);
}

std::vector<std::string> InputImpl::inject(const std::vector<std::string>& keys, int frames, glm::vec2 mouse) {
    std::vector<std::string> unknown;
    for (const std::string& name : keys) {
        const std::optional<Key> key = keyFromName(name); // keys, and "Mouse 1" / "Mouse 2" / "Mouse 3"
        const auto code = key ? static_cast<std::size_t>(*key) : kKeys;
        if (code >= kKeys) {
            unknown.push_back(name);
            continue;
        }
        current_[code] = true; // visible to the next update even if it runs this frame
        injected_[code] = frames;
    }
    injectedMouse_ += mouse;
    return unknown;
}

void InputImpl::injectPointer(std::optional<glm::vec2> pointer, std::optional<unsigned> buttons, float wheel,
                              int frames) {
    if (pointer) {
        injectedPointer_ = *pointer;
        // Held buttons: the pointer stays one update longer, so their release happens where they were
        // pressed (UIs that click on release, RmlUi, see a whole click).
        pointerFrames_ = buttons && *buttons != 0u ? frames + 1 : frames;
    }
    if (buttons) {
        if ((*buttons & 1u) && buttonFrames_[0] == 0) injectedClick_ = true; // a fresh left press
        for (std::size_t b = 0; b < buttonFrames_.size(); ++b) buttonFrames_[b] = (*buttons >> b) & 1u ? frames : 0;
        refresh(); // free-cursor play: visible to the next update even if it runs this frame
    }
    injectedWheel_ += wheel;
    eventWheel_ += wheel; // and the next frame's frameWheel, like a real notch
}

InputImpl& inputImpl() {
    static InputImpl instance;
    return instance;
}

Input& input() { return inputImpl(); }

void InputImpl::feedImGui() {
    if (!uiPointer_ && uiButtons_ == 0 && uiSent_ == 0 && uiWheel_ == 0.0f && !uiClick_) return;
    ImGuiIO& io = ImGui::GetIO();
    if (uiClick_) { // move, press, release: the queue trickles them over the next frames
        uiPointer_ = *uiClick_;
        io.AddMousePosEvent(uiClick_->x, uiClick_->y);
        const ImGuiMouseButton b = uiClickButton_ == 1 ? ImGuiMouseButton_Right : uiClickButton_ == 2 ? ImGuiMouseButton_Middle : ImGuiMouseButton_Left;
        io.AddMouseButtonEvent(b, true);
        io.AddMouseButtonEvent(b, false);
        uiClick_.reset();
    }
    if (uiPointer_) io.AddMousePosEvent(uiPointer_->x, uiPointer_->y);
    const unsigned want = uiButtons_;
    for (int b = 0; b < 3; ++b) {
        const unsigned bit = 1u << b;
        if ((want & bit) != (uiSent_ & bit)) io.AddMouseButtonEvent(b == 0 ? ImGuiMouseButton_Left : b == 1 ? ImGuiMouseButton_Right : ImGuiMouseButton_Middle, (want & bit) != 0);
    }
    uiSent_ = want;
    if (uiWheel_ != 0.0f) io.AddMouseWheelEvent(0.0f, uiWheel_), uiWheel_ = 0.0f;
}

} // namespace dangine
