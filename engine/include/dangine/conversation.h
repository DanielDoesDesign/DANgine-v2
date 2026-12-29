#pragma once
// Conversations: who says what, in what order, what the player may answer and what it changes.
// They are data (assets/dialogue/*.json, one file per speaker or per scene) so that talking to an
// NPC, the console and cutscenes all drive the same thing. A conversation's id is "<file>/<name>":
// "elder/talk" is the "talk" list in elder.json. Talking to an NPC (E) starts "<npc id>/talk".
//
//   {
//     "talk": [
//       {"do": "quest"},
//       {"if": "talk:idle", "say": "The vale is quiet, for now.", "choices": [
//           {"text": "Tell me about Greyhollow.", "goto": "village"},
//           {"text": "Farewell.", "goto": "end"}]},
//       {"goto": "end"},
//       {"id": "village", "speaker": "player", "say": "What is this place?"},
//       {"say": ["Greyhollow. Forty souls and a well.", "Mind the well."], "do": "set lore:greyhollow"}
//     ]
//   }
//
// Nodes run in order. Every key is optional:
//   id        a name for `goto`
//   speaker   "self" (default: whoever the conversation was started on), "player", an dangine::Npc id, or an
//             entity kind (Name::kind) in the level
//   say       a line or a list of lines; each is shown in a bubble over the speaker until it is done
//   if        a flag or list of flags (scene.flags) that must all be set; "!flag" must be unset.
//             A node whose conditions fail is skipped (its `goto` too).
//   do        an effect or list, applied when the node is entered (before its lines):
//               set <flag> | clear <flag> | give <item> [count] | start <quest> | finish <quest>
//               | quest (talkTo's quest step, below) | the game's own (addConversationEffect; the sandbox: shop)
//   choices   2-4 of {"text", "goto", "if", "do"} shown after the lines; the player picks with the
//             number keys, or the mouse wheel and E. A choice without `goto` goes to the next node.
//   goto      where to go after this node: a node id, or "end"; default the next node
//
// `quest` is the speaker NPC's quest step (quests.h questStep: offer, progress or hand-in, applied at
// once); the giver's quest lines are spoken as this node's lines, and the outcome is set for the rest
// of the conversation as a local flag: talk:offered, talk:progress, talk:completed or talk:idle. Put
// it before any line, so the bot's talkTo knows the outcome straight away.
//
// One conversation runs at a time (starting one ends the last). Its state is a Conversation
// component on the entity it was started on; conversationSystem steps it.
#include <dangine/scene.h>

#include <map>
#include <set>
#include <string>
#include <vector>

namespace dangine {

struct QuestBook;

// Declares a conversation effect of the game's own (the sandbox: "shop"), so conversation files
// using it load: it is `words` words long, the verb first. Scene::story.effect runs it.
void addConversationEffect(const std::string& verb, int words);

// An answer the player can pick.
struct ConvoChoice {
    std::string text;
    std::string next;                    // node id, "end", or "" (the node after the choosing one)
    std::vector<std::string> conditions; // shown only if all hold
    std::vector<std::string> effects;    // applied when picked
};

// One step of a conversation (see the format above).
struct ConvoNode {
    std::string id;
    std::string speaker; // "" = self
    std::vector<std::string> lines;
    std::vector<std::string> conditions;
    std::vector<std::string> effects;
    std::vector<ConvoChoice> choices;
    std::string next; // "" = the next node
};

// A parsed conversation: its id ("elder/talk") and nodes in file order.
struct ConversationDef {
    std::string id;
    std::vector<ConvoNode> nodes;
    // Index of the node named `nodeId`, or -1.
    int find(const std::string& nodeId) const;
};

// Every conversation, by id.
struct ConversationBook {
    std::map<std::string, ConversationDef> conversations;
    // The conversation `id`, or nullptr.
    const ConversationDef* find(const std::string& id) const;
};

// Adds the conversations of one file (`file` is its stem: ids become "<file>/<name>"). False with
// `error` on bad JSON or a bad node (unknown goto, more than 4 choices, ...).
bool parseConversations(ConversationBook& book, const std::string& file, const std::string& json, std::string& error);
// Loads every *.json in `dir` (relative to the executable, e.g. "assets/dialogue"). Bad files are
// logged and skipped; false if the folder is missing.
bool loadConversations(ConversationBook& book, const std::string& dir);

// True if every condition holds: "flag" is in `flags` or `local`, "!flag" is in neither.
bool conditionsMet(const std::vector<std::string>& conditions, const std::set<std::string>& flags,
                   const std::set<std::string>& local = {});

// The running conversation, on the entity it was started on ("self").
struct Conversation {
    ConversationDef def;
    int node = -1;                       // node being spoken (index into def.nodes)
    std::vector<std::string> pending;    // its lines, until they are handed to the speaker
    EntityId speaker = kNoEntity; // who says the node's lines
    std::string speakerName;
    std::string lastLine;                // the node's last line: held up while the player chooses
    bool speaking = false;               // the node's lines are on show (waiting for them to finish)
    std::vector<int> choices;            // choices on show (indices into the node's), empty if none
    int highlight = 0;                   // the choice E picks (index into `choices`)
    std::set<std::string> local;         // talk:offered, ... (from `quest`)
    std::string questResult = "idle";    // what `quest` did ("offered crypt", ...)
    float leash = 0.0f;                  // > 0: ends when the player is farther than this (metres)
    float wait = 0.0f;                   // a line with no speaker entity: seconds left in the message log
    const QuestBook* quests = nullptr;   // for quest effects (nullptr: scene.quests)
};

// Starts conversation `id` on `self` (ending any other). Runs it up to its first line or choice at
// once. False (and logged) if the id is unknown or `self` is not an entity.
bool startConversation(Scene& scene, EntityId self, const std::string& id);
// Starts an already built conversation (talkTo's default when an NPC has no "talk" file).
bool startConversation(Scene& scene, EntityId self, ConversationDef def);
// True while any conversation runs (cutscenes wait on this).
bool conversationActive(const Scene& scene);
// Ends the running conversation (bubbles stop). Effects already applied stay.
void endConversation(Scene& scene);

// Talking to an NPC (talkTo): starts "<npc id>/talk" if there is one, else speaks its quest lines
// or idle line; ends when the player walks away. Returns the quest outcome (questStep's result).
std::string talkConversation(Scene& scene, EntityId npc, const QuestBook& book);

// Player input while a conversation runs. pickChoice: number key `index` (0-based); false if no
// such choice is on show. moveChoice: mouse wheel (+1 down, -1 up). conversationUse: E picks the
// highlighted choice, else skips the current line; returns what happened.
bool pickChoice(Scene& scene, int index);
void moveChoice(Scene& scene, int delta);
std::string conversationUse(Scene& scene);
// Choices on show now (0 when none, or no conversation).
int conversationChoices(const Scene& scene);

// Says lines, waits for them, applies effects, shows choices; ends a conversation whose player
// walked off. Call once per game update, before dialogueSystem.
void conversationSystem(Scene& scene, float dt);
// The choice list, small and near the bottom of the screen (on the UI canvas, after the HUD).
void drawConversation(const Scene& scene, const Canvas2D& canvas); // canvas: a 2D stage's (Renderer::pixel2d / hud)
// Console command `convo` and watches sb_convo_node (node index, -1 none) and sb_convo_choices.
void registerConversationCommands(Scene& scene);

} // namespace dangine
