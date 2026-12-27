#pragma once
// The AdvancedAIAgent's brain (brain/ai_brain.gd over brain_base.gd), the brain type "ai":
//   - AGRO: the perception's DetectOthers sphere (player_perception.tscn, 20 m) sees an enemy agent
//     (another character-bodied agent of an enemy team; mobs are not bodies it detects) and the
//     brain holds shoot_range 5 m +- 1 m from it, aims at it and holds the trigger (_do_shoot_at).
//     It lets go when the target leaves the sphere or dies (clear_agro).
//   - WANDER, the fallback of an empty task queue: every roam_interval (1 s) a random one of the nine
//     WANDER_DIRS (standing still among them), aimed a random way 0.1..3 m out.
// The task queue (move to point, attack, retreat; pushed by GOAP or a team coordinator) is not
// ported yet: nothing in the source pushes tasks so far. Nor the obstacle ray's jet.
// A Frozen agent (the countdown, team_game.gd set_frozen) wants nothing.
namespace squadfare {

// An agent held still (TeamGame: from READY until the match starts).
struct Frozen {};

void registerAiBrain();

} // namespace squadfare
