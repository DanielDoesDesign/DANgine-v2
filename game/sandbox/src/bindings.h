#pragma once
// Key bindings: each action is a cvar holding a key name (bind_forward = "W", see
// dangine::keyName), so they are rebindable in Settings > Controls and saved with the settings.
#include <dangine/input.h>

#include <string>
#include <vector>

enum class Act { Forward, Back, Left, Right, Jump, Down, Run, Attack, AttackAlt, Use, Potion, Noclip, Edit, Nudge, GizmoMode, Fly };

struct BindingDef {
    Act act;
    const char* cvar;
    const char* label;
    const char* key; // default
};
const std::vector<BindingDef>& bindingDefs();

void registerBindings(); // the bind_* cvars (once, at start-up)
dangine::Key boundKey(Act act);
bool held(const dangine::Input& in, Act act);
bool hit(const dangine::Input& in, Act act); // went down this frame
