#pragma once
// Key bindings: each action is a cvar holding a key name (bind_forward = "W", see
// dangine::keyName), so they are rebindable in Settings > Controls and saved with the settings.
// The engine's own actions are Act (moving, the editor's keys); a game adds its own through
// registerBindings and gets an Action for each.
#include <dangine/input.h>

#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// The engine's rebindable actions.
// Forward .. Run are the player's movement (its commands, the studio's Game controls); the rest are the
// editor's (noclip and the fly camera's up / down too: Editor controls) and the engine's (F1, F4, F10, F12).
enum class Act { Forward, Back, Left, Right, Jump, Run, Noclip, FlyUp, Down, Edit, Nudge, GizmoMove, GizmoRotate, GizmoScale, RotateLeft, Fly, Studio, Overlay, EngineMenu };

// An action: its index in bindingDefs().
using Action = int;

// One action's cvar, menu label and default key.
struct BindingDef {
    const char* cvar;
    const char* label;
    const char* key;     // default
    bool editor = false; // the editor's own: the studio's Settings > Editor controls (the game's: Game controls)
    bool engine = false; // the engine's own (F1, F4, F10, F12): F12 > Settings > Bindings, kept in engine_settings.json
    const char* pad = "";        // the controller button by default ("Pad South", "Pad LS Up"...): the cvar <cvar>_pad
    const char* intent = nullptr; // the intent action it sets (playerAction name, "dodge"): input_commands.h
};
// A binding's controller cvar: "<cvar>_pad" (the game's and the movement bindings have one).
std::string padCvar(const BindingDef& d);
// All bindings, in Settings > Controls order (filled by registerBindings).
const std::vector<BindingDef>& bindingDefs();

// The bind_* cvars, once at start-up: the engine's movement keys, then the game's actions, then the
// engine's other keys (noclip, the editor's). Returns the game's Actions, in the order given.
std::vector<Action> registerBindings(const std::vector<BindingDef>& game = {});
Action action(Act act);
// A saved key for a binding's cvar: set now if it is registered, else kept and applied when
// registerBindings registers it (a game's bindings come after the saved settings load).
void restoreBinding(const std::string& cvar, const std::string& key);
// The engine's bindings (BindingDef::engine), registered before the saved engine settings load
// (the engine menu does it); in Act order.
std::vector<BindingDef> engineBindings();
void registerEngineBindings();
bool isEngineBinding(std::string_view cvar);

// The key an action is bound to now (parsed from its cvar).
Key boundKey(Action action);
// An engine action's key, by its cvar: it works before (or without) registerBindings. The engine
// menu's key falls back to F12 when its binding is empty or unknown, so the menu stays reachable.
Key boundKey(Act act);
// The controller button an action is bound to now (none: Key{}).
Key boundPad(Action action);
// What to show for an action in hints and tooltips: its key, or its controller button while the
// player is on a controller (Input::inputMode) and it has one.
std::string bindingLabel(Action action);
// True while the action's key (or controller button) is down.
bool held(const Input& in, Action action);
bool hit(const Input& in, Action action); // went down this frame
inline bool held(const Input& in, Act act) {
    const Key k = boundKey(act);
    return static_cast<int>(k) != 0 && in.down(k);
}
inline bool hit(const Input& in, Act act) {
    const Key k = boundKey(act);
    return static_cast<int>(k) != 0 && in.pressed(k);
}

} // namespace dangine
