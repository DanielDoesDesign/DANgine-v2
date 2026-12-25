#pragma once
// Key bindings: each action is a cvar holding a key name (bind_forward = "W", see
// dangine::keyName), so they are rebindable in Settings > Controls and saved with the settings.
#include <dangine/input.h>

#include <string>
#include <vector>

// Every rebindable action.
enum class Act { Forward, Back, Left, Right, Jump, Down, Run, Attack, AttackAlt, Use, Potion, Noclip, Edit, Nudge, GizmoMove, GizmoRotate, GizmoScale, GizmoFull, Fly };

// One action's cvar, menu label and default key.
struct BindingDef {
    Act act;
    const char* cvar;
    const char* label;
    const char* key; // default
    bool editor = false; // the editor's own: in its Editor controls window, not the game's Settings > Controls
};
// All bindings, in Settings > Controls order.
const std::vector<BindingDef>& bindingDefs();

void registerBindings(); // the bind_* cvars (once, at start-up)
// The key an action is bound to now (parsed from its cvar).
dangine::Key boundKey(Act act);
// True while the action's key is down.
bool held(const dangine::Input& in, Act act);
bool hit(const dangine::Input& in, Act act); // went down this frame
