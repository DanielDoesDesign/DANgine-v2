#pragma once
// The sandbox's own rebindable actions (the engine's are in bindings.h): they sit between the
// movement keys and the engine's other keys in Settings > Controls.
#include <dangine/bindings.h>

enum class Play { Attack, AttackAlt, Use, Potion };

void registerGameBindings(); // every bind_* cvar, the engine's too (once, at start-up)
dangine::Action action(Play play);
inline bool held(const dangine::Input& in, Play play) { return dangine::held(in, action(play)); }
inline bool hit(const dangine::Input& in, Play play) { return dangine::hit(in, action(play)); }
