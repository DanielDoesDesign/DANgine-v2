#pragma once
// SDL-backed implementation of the public Input interface.
#include <dangine/input.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_video.h>
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace dangine {

class InputImpl final : public Input {
public:
    void attach(SDL_Window* window) { window_ = window; }
    SDL_Rect captureArea_{0, 0, 0, 0};
    // Input belongs to game updates (ticks), not rendered frames: presses, mouse motion, the wheel
    // and clicks gather over the frames until an update has seen them. A frame that runs no tick
    // loses nothing; a frame that runs two gives the second no repeat of the first one's press.
    void handleEvent(const SDL_Event& e);  // for every polled event
    void endEvents(bool keyboardBlocked);  // after polling; blocked = ImGui owns the keyboard
    void afterUpdate();                    // after a game update: consumes its presses, motion and one injected frame
    void discardFrame();                   // a paused frame (no update, none stepped): drops what it gathered
    // The engine, around a frame's drawing: while set, pressed() and pointerClicked() also answer for
    // the presses and clicks this frame's updates consumed, so a menu that reads them as it draws
    // (after the ticks) sees each one once. Cleared again at the next endEvents.
    // A frame that draws before any update has used a press sees it once: the frames after it (and
    // the frame whose update then uses it) do not see it again (drawSeen_).
    void setDrawing(bool drawing);

    bool down(Key key) const override;
    bool pressed(Key key) const override;
    glm::vec2 mouseDelta() const override { return muted_ ? glm::vec2(0.0f) : mouseDelta_ + injectedMouse_; }
    float mouseWheel() const override { return muted_ ? 0.0f : wheel_ + injectedWheel_; }
    float frameWheel() const override { return muted_ ? 0.0f : frameWheel_; }
    void setMuted(bool muted) override { muted_ = muted; }
    bool muted() const override { return muted_; }
    InputMode inputMode() const override { return mode_; }
    bool controllerConnected() const override { return pad_ != nullptr; }
    bool mouseCaptured() const override { return captured_; }
    void setMouseCaptured(bool captured) override;
    bool freeCursor() const override { return freeCursor_; }
    void setFreeCursor(bool on) override;
    glm::vec2 pointer() const override {
        return captured_ ? glm::vec2(-1.0f) : pointerFrames_ > 0 ? injectedPointer_ : pointer_;
    }
    bool pointerClicked() const override {
        const bool pending = clicked_ || injectedClick_;
        return (drawing_ ? (pending && !drawSeenClick_) || frameClicked_ : pending) && !captured_ && !muted_;
    }
    bool pointerDown(int button) const override;
    std::optional<Key> anyPressed() const override;
    void setPointer(glm::vec2 ui) { pointer_ = ui; } // engine: real cursor in UI pixels (an injected one wins)
    // Engine, every frame: where the game is shown (window coordinates). A captured cursor is held
    // inside it, and let go at its centre.
    void setCaptureArea(const SDL_Rect& area);

    // Devtools: hold keys (SDL key names, e.g. "W", "Space", "Left Shift") for the next `frames`
    // game updates, and add a mouse delta to the next update. Counting game updates (not
    // rendered frames) makes injection exact with engine_pause / engine_step.
    // Returns unknown key names.
    std::vector<std::string> inject(const std::vector<std::string>& keys, int frames, glm::vec2 mouse);
    // Devtools: the free cursor. `pointer` (UI pixels) overrides the real cursor and `buttons`
    // (bit 0 left, 1 right, 2 middle) replaces the injected held set, each for the next `frames`
    // game updates; `wheel` adds notches to the next update. An injected left press that was not
    // already held is a pointerClicked for the next update. Nothing here is cleared by
    // beginFrame, only consumed by afterUpdate, so a call made after endEvents (MCP pump) or
    // while paused reaches the next update intact.
    void injectPointer(std::optional<glm::vec2> pointer, std::optional<unsigned> buttons, float wheel, int frames);
    // The same for ImGui (window pixels, origin top-left): the editor's windows and views. Like a
    // real mouse, the pointer and buttons stay as last set (buttons {} releases).
    // A click at `at` (ImGui coordinates): move there, press and release `button` (0 left, 1 right,
    // 2 middle); ImGui's event queue spreads them over the next frames.
    void injectWindowClick(glm::vec2 at, int button) { uiClick_ = at, uiClickButton_ = button; }
    void injectWindowPointer(std::optional<glm::vec2> pointer, std::optional<unsigned> buttons, float wheel) {
        if (pointer) uiPointer_ = pointer;
        if (buttons) uiButtons_ = *buttons;
        uiWheel_ += wheel;
    }
    // Engine: once per frame, between the platform's ImGui frame and ImGui::NewFrame.
    void feedImGui();

private:
    static constexpr std::size_t kKeys = 560; // the keyboard's scancodes, the mouse buttons (500..), the controller (520..)
    bool muted_ = false; // setMuted
    SDL_Window* window_ = nullptr;
    std::array<bool, kKeys> current_{};
    std::array<bool, kKeys> previous_{}; // as the last update saw them: pressed = down now, up then
    std::array<bool, kKeys> real_{};     // the keyboard and captured buttons, as of endEvents
    std::array<int, kKeys> injected_{}; // remaining frames per injected key
    glm::vec2 mouseDelta_{0.0f};
    glm::vec2 injectedMouse_{0.0f};
    float wheel_ = 0.0f;
    float eventWheel_ = 0.0f, frameWheel_ = 0.0f; // this frame's events' wheel (frameWheel), set at endEvents
    bool captured_ = false;
    bool freeCursor_ = false;
    bool buttonsAreKeys() const { return captured_ || freeCursor_; } // Key::MouseLeft... from held_
    glm::vec2 pointer_{-1.0f};
    bool clicked_ = false;
    bool drawing_ = false;                 // setDrawing
    std::array<bool, kKeys> framePressed_{}; // presses this frame's updates consumed (read while drawing)
    bool frameClicked_ = false;              // likewise a click
    std::array<bool, kKeys> drawSeen_{};     // presses no update has used yet that a frame's drawing has seen
    bool drawSeenClick_ = false;             // likewise a click
    // Mouse buttons held, from our own down/up events: only presses that begin while captured (or
    // over the picture in free-cursor play) count, and capture changes clear them (a release lost across a relative-mode switch must
    // not leave a button stuck down).
    std::uint32_t held_ = 0;
    glm::vec2 injectedPointer_{-1.0f};
    std::optional<glm::vec2> uiClick_; // injectWindowClick, sent at the next feedImGui
    int uiClickButton_ = 0;
    int pointerFrames_ = 0;             // remaining updates the injected pointer holds
    std::array<int, 3> buttonFrames_{}; // remaining updates per injected button
    bool injectedClick_ = false;
    float injectedWheel_ = 0.0f;
    std::optional<glm::vec2> uiPointer_;
    unsigned uiButtons_ = 0, uiSent_ = 0; // held, and as ImGui last heard
    float uiWheel_ = 0.0f;

    InputMode mode_ = InputMode::Keyboard;
    SDL_Gamepad* pad_ = nullptr; // the first controller connected
    void openPad();              // the first controller there is, if none is open
    void readPad();              // its buttons, sticks and triggers into real_
    void refresh(); // current_ from the real state and the injected keys
    void consumeEdges();
};

InputImpl& inputImpl();

} // namespace dangine
