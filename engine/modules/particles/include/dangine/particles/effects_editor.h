#pragma once
// The studio's Effects tab (docs/engine/particles.md, "The Effects tab"): dangine_particles_editor, a
// library beside the module that games link only in their editor builds (it brings ImPlot). It
// registers the tab's workspace with the editor (studio_workspace.h):
//   - the effect list (New, Duplicate, Save, Reload);
//   - a preview: the effect on a dummy standing, circling or flying, seen from the side, from above
//     or as the iso camera sees it, drawn as the game draws it (ParticleSystem::draw, into a sub-viewport);
//   - the effect's fields, its emitters', the size curve (ImPlot) and the colour gradient.
// Every edit applies at once (setEffect): the game's next use of the effect plays it.
//
//   dangine::particles::registerEffectsEditor(); // the game's editor layer, at start
namespace dangine::particles {

void registerEffectsEditor();

} // namespace dangine::particles
