#pragma once
// The editor's brain panels (docs/design/BRAIN_EDITOR.md, docs/editor/editor.md "Brain"): watching an
// agent think and editing its tree, over the tracked agent's think records (dangine/ai/brain_trace.h).
// The studio's Brain tab shows them all; Quick Edit's Brain panel is the compact, read-only one.
#include <dangine/registry.h>

namespace dangine {

struct Scene;
struct ThinkRecord;

// The agents with a brain: name, brain type, state, decision; a click tracks one.
void brainAgentsPanel(Scene* scene);
// The tracked agent's tree as a graph, the shown think's walk lit (taken, failed, passed, off). Click a
// node to pick it; with `edit`, the picked node's switch and order below, Save and Revert of the edits.
void brainTreePanel(Scene* scene, bool edit);
// What it knew at the shown think, its blackboard, its brain's state now.
void brainKnowledgePanel(Scene* scene);
// The brain type's tuning row (brain_trace.h's BrainTuning) to edit: each change a cell tweak; Save bakes.
void brainTuningPanel(Scene* scene);
// The think records along a strip, decision changes marked: scrub to show one; Live follows the newest.
// `running`: the game runs under the studio (Run); `step`: one think asked for. Both read and written.
void brainTimelinePanel(bool& running, bool& step, bool canRun);
// Quick Edit's Brain panel: the tracked agent, its path, leaf and what it knew; Track / Stop for the
// selected entity `selected` (kNoEntity: none).
void brainQuickPanel(Scene* scene, EntityId selected);

// Quick Edit's Brain panel stays up in play while an agent is tracked (on at first; kept in
// editor_settings.json as brain_in_play): the game runs only in play, so that is where it moves.
bool brainPanelInPlay();
void setBrainPanelInPlay(bool on);

// The record the panels show (null: none yet).
const ThinkRecord* shownThinkRecord();

} // namespace dangine
