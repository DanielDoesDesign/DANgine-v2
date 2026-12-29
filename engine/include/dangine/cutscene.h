#pragma once
// Cutscenes: scripted scenes in assets/cutscenes/<name>.json, run by the engine's Sequence. While
// one plays it owns the camera, the player stands still, black bars frame the picture, and
// Space / E / Enter skips to the end. Written as data so a scene can be made (by hand or by an
// LLM) without code:
//
//   { "steps": [
//       {"fade": {"to": 1, "time": 0}},                                  black at once
//       {"spawn": {"id": "hero", "model": "assets/models/bb/actor.bbmodel", "at": [40, 92], "yaw": 180, "clip": "idle"},
//        "camera": {"pos": [52, 14, 120], "look": [40, 2, 100], "time": 0}},
//       {"fade": {"to": 0, "time": 1.5}, "title": {"text": "DANGINE", "sub": "a tale", "time": 3}},
//       {"move": {"id": "hero", "to": [39, 104], "time": 4, "clip": "walk", "then": "idle"},
//        "camera": {"pos": [44, 3, 110], "look": [39, 1.5, 104], "time": 4, "ease": "in_out_quad"}},
//       {"say": {"id": "elder", "text": ["You came!", "Listen..."]}},
//       {"anim": {"id": "hero", "clip": "nod", "wait": true}},
//       {"wait": 1},
//       {"flag": "seen:intro"},
//       {"remove": "hero"}
//   ] }
//
// A step is an object: every verb in it starts together and the step ends when all are done.
// Verbs:
//   camera {pos [x,y,z], look [x,y,z], time, ease}  fly the camera there (time 0: cut)
//   spawn  {id, model (a .bbmodel), at [x,z], y (default: the ground), yaw, clip}  an actor
//   move   {id, to [x,z], time, clip (while moving), then (clip after)}  walks, facing the way
//   turn   {id, yaw, time}         anim {id, clip, loop, wait (until the clip ends)}
//   say    {id, text (line or list), name}  bubbles over the speaker; waits until the lines are done
//   fade   {to 0..1 (1 = black), time}       title {text, sub, time}   letterbox bool
//   wait   seconds                 flag "name" (sets a world flag)   remove "id"
// `id` is an actor spawned by the scene, or anything findSpeaker knows: an NPC id ("elder"), an
// entity kind, or "player". Easing names: dangine::easeFromName ("linear", "in_out_quad", ...).
#include <dangine/scene.h>

#include <string>

namespace dangine {

class Input;
class Canvas2D;
struct Camera;

// Loads and starts a scene (ends the one playing). False with a reason in `error`.
bool playCutscene(Scene& scene, const std::string& name, const Camera& from, std::string& error);
bool cutsceneActive();
// Ends the scene at once (its end state: skipped), removing its actors.
void stopCutscene(Scene& scene);
// Runs the scene; `skip` (Space / E / Enter this frame) jumps to its end.
void cutsceneSystem(Scene& scene, float dt, bool skip);
// The scene's camera (only while one plays).
const Camera& cutsceneCamera();
// Letterbox bars, the fade and the title, over the frame (UI canvas).
void drawCutscene(const Canvas2D& canvas); // a 2D stage's canvas (Renderer::pixel2d / hud)
// Name, step and step count of the scene playing (tools, watches).
std::string cutsceneName();
int cutsceneStep();

} // namespace dangine
