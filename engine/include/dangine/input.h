#pragma once
// Keyboard / mouse state for games. Key values match USB HID usage codes (= SDL scancodes),
// so they map 1:1 without exposing SDL types.
#include <glm/vec2.hpp>
#include <cstdint>
#include <optional>
#include <string>

namespace dangine {

// Keys and mouse buttons by USB HID usage code (the letters, digits, F-keys and arrows used here).
enum class Key : std::uint16_t {
    A = 4, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num1 = 30, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9, Num0,
    Return = 40, Escape = 41, Backspace = 42, Tab = 43, Space = 44,
    Grave = 53,
    F1 = 58, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    Insert = 73, Home, PageUp, Delete, End, PageDown,
    Right = 79, Left = 80, Down = 81, Up = 82,
    LCtrl = 224, LShift = 225, LAlt = 226, RCtrl = 228, RShift = 229, RAlt = 230,
    // Mouse buttons share the key state (while the mouse is captured by the game, or in free-cursor play).
    MouseLeft = 500, MouseRight = 501, MouseMiddle = 502,
    MouseX1 = 503, MouseX2 = 504, // the side buttons: back (X1, "Mouse 4") and forward (X2, "Mouse 5")
    // A controller (SDL3 gamepad, the first one connected), as keys too: buttons by position (South is
    // A on an Xbox pad, Cross on a PlayStation one), then the sticks' directions and the triggers
    // pushed past half way. Names: "Pad South", "Pad LB", "Pad LS Up", "Pad RT"... (keyName).
    PadSouth = 520, PadEast, PadWest, PadNorth, PadBack, PadGuide, PadStart, PadLeftStick, PadRightStick,
    PadLeftShoulder, PadRightShoulder, PadUp, PadDown, PadLeft, PadRight, // SDL_GamepadButton order
    PadLeftStickUp = 540, PadLeftStickDown, PadLeftStickLeft, PadLeftStickRight,
    PadRightStickUp, PadRightStickDown, PadRightStickLeft, PadRightStickRight,
    PadLeftTrigger, PadRightTrigger,
};
inline constexpr bool isPadKey(Key k) { return k >= Key::PadSouth && k <= Key::PadRightTrigger; }

// What the player used last: the keyboard and mouse, or a controller. Hints and tooltips name an
// action's key or button by it (bindings.h: bindingLabel).
enum class InputMode { Keyboard, Controller };

// Per-frame input state. Read it in onUpdate; get the instance with input().
class Input {
public:
    virtual ~Input() = default;
    virtual bool down(Key key) const = 0;    // held this frame
    virtual bool pressed(Key key) const = 0; // went down this frame
    virtual glm::vec2 mouseDelta() const = 0; // pixels moved this frame (while captured)
    virtual float mouseWheel() const = 0;     // wheel notches this frame (+ = away from the user)
    // The wheel notches this rendered frame's events brought, for code that reads the wheel once a
    // frame (onRender, a camera's zoom) instead of in onUpdate: the ticks do not use it up, so a
    // frame that ran a tick before you read it still has it (mouseWheel would be 0 by then).
    virtual float frameWheel() const { return mouseWheel(); }
    // Captured: the cursor is hidden and held, mouseDelta turns the camera.
    virtual bool mouseCaptured() const = 0;
    virtual void setMouseCaptured(bool captured) = 0;
    // Free-cursor play (a game aimed with the mouse): the cursor stays visible and free over the game,
    // pointer() is where it points, and the mouse buttons pressed over the picture (not over an ImGui
    // window) are keys (Key::MouseLeft...) as when captured. Capturing still works (the editor's look).
    virtual bool freeCursor() const = 0;
    virtual void setFreeCursor(bool on) = 0;
    // The free (uncaptured) cursor for menus, in the 2D overlay's UI pixels; (-1, -1) when it is
    // captured or outside the picture. `pointerClicked`: left button went down this frame.
    virtual glm::vec2 pointer() const = 0;
    virtual bool pointerClicked() const = 0;
    // A mouse button held over the free cursor (0 left, 1 right, 2 middle); false while captured
    // (then the buttons are keys: Key::MouseLeft..., as they are in free-cursor play too).
    virtual bool pointerDown(int button) const = 0;
    // A key (or mouse button) that went down this frame, for "press a key" prompts.
    virtual std::optional<Key> anyPressed() const = 0;
    // Muted: keys, clicks, the wheel and mouse movement read as nothing (the pointer keeps its
    // place). The scene machine mutes it for a state a state above filters input from.
    virtual void setMuted(bool muted) = 0;
    virtual bool muted() const = 0;
    // The last input's kind: a key, a mouse button or a mouse move, or a controller button or stick.
    virtual InputMode inputMode() const { return InputMode::Keyboard; }
    virtual bool controllerConnected() const { return false; }
};

// Names for key bindings: SDL's key names ("W", "Space", "Left Shift", "F4") and
// "Mouse 1/2/3/4/5". keyFromName returns nullopt for an unknown name.
std::string keyName(Key key);
std::optional<Key> keyFromName(const std::string& name);

// The engine's input state.
Input& input(); // engine-owned, valid while dangine::run() is running

} // namespace dangine
