#pragma once
// Dialogue: lines spoken by entities, shown as pixel speech bubbles over the speaker's head (the
// engine's speech_bubble.h on the UI canvas), typed out, held, then the next line. The player's
// own lines show as a subtitle box at the bottom of the screen (first person: no head to point at).
//
// Composition: an entity speaks while it has a Speech component; dialogueSystem advances it and
// removes it when the last line is done; drawDialogue draws the bubbles after the 3D scene and
// before the HUD. Callers (quests, cutscenes, conversations) only use the functions below.
//
//   say(scene, npc, {"Hello.", "Fine day."});                     // queue of lines, auto-advancing
//   sayLine(scene, scene.playerEntity, "Where am I?", 2.5f);         // one line held 2.5 s after typing
//   say(scene, npc, lines, {.autoAdvance = false});                // cutscene: waits for advanceSpeech
//   while (isSpeaking(scene, npc)) ...
#include <dangine/scene.h>

#include <string>
#include <vector>

namespace dangine {

// The lines an entity is saying (present only while it speaks).
struct Speech {
    std::vector<std::string> queue; // lines still to come after `line`
    std::string line;               // the line on show
    std::string name;               // speaker's name on the bubble ("" = none)
    float typed = 0.0f;             // characters of `line` shown so far (typewriter)
    float hold = 0.0f;              // seconds the finished line has been on show
    float holdFor = 0.0f;           // seconds to hold a finished line before the next (<= 0: by length)
    float height = 2.3f;            // bubble anchor above the entity's position (metres)
    bool autoAdvance = true;        // false: a finished line waits for advanceSpeech
    bool log = false;               // also say each line (scene.say: the game's message log) as it starts
    float visibility = 0.0f;        // 0..1 eased toward visible (occlusion / distance fades)
    int spoken = 0;                 // lines started so far (for callers that count)
};

// How say() delivers its lines.
struct SayOptions {
    std::string name;           // shown on the bubble; empty: the entity's dangine::Npc name (none for the player)
    float seconds = 0.0f;       // hold each finished line this long (0: from its length)
    bool autoAdvance = true;    // false: each line waits for advanceSpeech (cutscenes, E)
    bool queue = false;         // append after what the entity is already saying (else replace it)
    bool log = false;           // also say the lines (scene.say) as "Name: line"
    float height = 0.0f;        // bubble height above the entity's origin (0: from its sprite / model)
};

// Starts `entity` saying `lines` (replacing, or queued after, what it is saying). Empty lines are skipped.
void say(Scene& scene, EntityId entity, const std::vector<std::string>& lines, const SayOptions& options = {});
// One line, held `seconds` once typed (0: from its length).
void sayLine(Scene& scene, EntityId entity, const std::string& text, float seconds = 0.0f);
// True while `entity` has a line on show or queued.
bool isSpeaking(const Scene& scene, EntityId entity);
// Ends whatever `entity` is saying (the bubble disappears).
void stopSpeaking(Scene& scene, EntityId entity);
// The player's "next" (E, click): finishes typing the current line, or moves on to the next line
// (ending the speech after the last). False if `entity` is not speaking.
bool advanceSpeech(Scene& scene, EntityId entity);
// Seconds a finished line stays up before auto-advancing, from its length.
float speechHoldSeconds(const std::string& line);

// Typewriter, holds and auto-advance for every Speech. Call once per game update.
void dialogueSystem(Scene& scene, float dt);
// Draws the bubbles for `camera` on the UI canvas: after the 3D scene, before the HUD. Speakers
// out of range or hidden behind level geometry are not drawn; the nearest is drawn last (on top)
// and overlapping bubbles are nudged upward. Returns how many bubbles were drawn.
int drawDialogue(Scene& scene, const Canvas2D& canvas, const Camera& camera); // canvas: a 2D stage's (Renderer::pixel2d / hud)

// The entity a console argument names: "player", an entity number, or the nearest entity whose
// dangine::Npc id or prefab kind matches. kNoEntity if none.
EntityId findSpeaker(Scene& scene, const std::string& who);
// Console: `speak <who> [text]` (no text: stop) and `speak_next [who]` (like E on a speaker).
void addDialogueCommands(Scene& scene);

} // namespace dangine
