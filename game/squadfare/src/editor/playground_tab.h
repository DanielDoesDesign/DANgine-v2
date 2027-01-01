#pragma once
// Squadfare's Playground tab (docs/design/WEAPONS.md, "The live game in a tab"): the proof that a studio
// tab can run the game itself, and the pattern other tabs' previews follow (game_preview.h: Weapons,
// Agents). Switching to it stops the running level and starts test_box straight in; the tab shows
// only the game's frame. Back on the Level tab,
// its level returns with its unsaved edits. Editor builds only.

namespace squadfare {

void registerPlaygroundTab();

} // namespace squadfare
