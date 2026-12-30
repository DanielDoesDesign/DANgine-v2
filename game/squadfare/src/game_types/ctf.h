#pragma once
// Capture the Flag (game type "ctf"; not in the source, which had flags and stands with no rules): each
// side has a flag stand and its flag. Touch the enemy's flag to take it; carry it to your own stand
// while your own flag is home to capture (a point; the flag goes back). A carrier who dies drops it;
// a dropped flag goes home when a defender touches it, or after sf_ctf_return seconds. First to
// sf_ctf_captures wins; when the clock runs out (sf_match_length) the most captures wins, equal is a
// draw (match.h). Only agents (the player, the AI teammates and enemies) carry flags, not mobs. Agents
// respawn at their team's spawn points (respawn.cpp).
// A level plays CTF with a flag_stand per side ("ctf" in its modes); a side without a flag gets one
// on its stand when the match starts.
#include <dangine/scene.h>

namespace squadfare {

// On a flag in a CTF match: its side's stand and where it is.
struct CtfFlag {
    int team = 0;
    dangine::EntityId stand = dangine::kNoEntity;
    dangine::EntityId carrier = dangine::kNoEntity; // kNoEntity: at its stand, or dropped
    float droppedFor = -1.0f;                        // seconds on the ground (-1: not dropped)
};

// Console sf_ctf; watches sf_ctf_ours, sf_ctf_theirs, sf_ctf_carrying (the player carries the enemy flag);
// cvars sf_ctf_captures, sf_ctf_return. Resets with each level.
void registerCtf(dangine::Scene& scene);
// Can this level play CTF: a flag stand on each side.
bool ctfValid(const dangine::Scene& scene);
// The match decided on CTF: each side's flag on its stand (made where missing), the scores 0.
void ctfStart(dangine::Scene& scene);
// The fixed tick while the match runs: pickups, carrying, drops, returns, captures.
void ctfSystem(dangine::Scene& scene, float dt);
int ctfScore(int team);
int ctfCapturesToWin();

} // namespace squadfare
