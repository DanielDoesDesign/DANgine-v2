#pragma once
// The engine's intro (docs/design/SCENE_STACK.md): the one scene state the engine owns itself, a
// short placeholder splash before the game's first state. "DANgine" in block pixels, its letters
// coming in one after another, the brief's line under it, then a fade; about 2.6 s. Any key or
// click skips it.
//
// introWanted() is false with the cvar `intro` 0, and with 1 (the default) in hidden runs (tests,
// agents); 2 shows it even there. A host that starts in a tool (the studio) skips it too.
#include <dangine/scene_machine.h>

#include <string>

namespace dangine {

// Registers the state "intro" on `machine`; when it ends it asks for `next`.
void addEngineIntro(SceneMachine& machine, std::string next);
// The cvar `intro` (registered here) and the run allow it.
bool introWanted();
// Registers the cvar `intro` (once): the engine menu keeps it between runs ("Skip intro").
void registerIntroCvar();

// "no_game": dangine.exe's state with no game loaded (a dark window, the F12 / console hint).
void addEngineNoGame(SceneMachine& machine);

} // namespace dangine
