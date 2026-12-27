#pragma once
// Key bindings: each action is a cvar holding a key name (bind_forward = "W", see
// dangine::keyName), so they are rebindable in Settings > Controls and saved with the settings.
// The engine's own actions are Act (moving, the editor's keys); a game adds its own through
// registerBindings and gets an Action for each.
#include <dangine/input.h>

#include <string>
#include <vector>

namespace dangine {

// The engine's rebindable actions.
enum class Act { Forward, Back, Left, Right, Jump, Down, Run, Noclip, Edit, Nudge, GizmoMove, GizmoRotate, GizmoScale, GizmoFull, Fly, Studio };

// An action: its index in bindingDefs().
using Action = int;

// One action's cvar, menu label and default key.
struct BindingDef {
    const char* cvar;
    const char* label;
    const char* key;     // default
    bool editor = false; // the editor's own: in its Editor controls window, not the game's Settings > Controls
};
// All bindings, in Settings > Controls order (filled by registerBindings).
const std::vector<BindingDef>& bindingDefs();

// The bind_* cvars, once at start-up: the engine's movement keys, then the game's actions, then the
// engine's other keys (noclip, the editor's). Returns the game's Actions, in the order given.
std::vector<Action> registerBindings(const std::vector<BindingDef>& game = {});
Action action(Act act);
// A saved key for a binding's cvar: set now if it is registered, else kept and applied when
// registerBindings registers it (a game's bindings come after the saved settings load).
void restoreBinding(const std::string& cvar, const std::string& key);
// The key an action is bound to now (parsed from its cvar).
Key boundKey(Action action);
inline Key boundKey(Act act) { return boundKey(action(act)); }
// True while the action's key is down.
bool held(const Input& in, Action action);
bool hit(const Input& in, Action action); // went down this frame
inline bool held(const Input& in, Act act) { return held(in, action(act)); }
inline bool hit(const Input& in, Act act) { return hit(in, action(act)); }

} // namespace dangine
