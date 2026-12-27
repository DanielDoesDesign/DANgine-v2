#pragma once
// The source's SpawnerOverlay (Game/UI/Overlays/spawner_overlay.gd) in the editor:
//  - the selected spawner's settings, under its params in the Selection panel (the studio and
//    Quick Edit), saved with the level in its "props": mode (Manual, or Diff 1..N from the
//    difficulty table), time between waves (the source's presets, 0.5..10 min), the flow field its
//    mobs follow, Manual's archetype, the spawn interval, a wave at the start;
//  - Quick Edit's Spawner panel, which sits beside the selected spawner on the screen: the next
//    wave (m:ss), status, queue, "spawn now", "debug field", and the wave its difficulty sends
//    (spawn_delay, quantity and each archetype's weight from spawner_difficulty.csv), editable,
//    with Save writing the table.
#include <dangine/editor/editor_host.h>

namespace squadfare {

void addSpawnerPanel(dangine::EditorLayer& layer);

} // namespace squadfare
