#pragma once
// People and quests. The world remembers facts as flags ("cleared:crypt", "quest:crypt:done");
// quests (assets/quests.json) are offered by an NPC once their "requires" flag is set, and
// complete when their `goal` flag is set (usually by a dungeon's boss dying). Talking to the
// giver again hands out the reward. Dungeon doors can be dangine::Sealed until a flag is set.
#include <dangine/scene.h>

#include <nlohmann/json.hpp>

#include <string>
#include <vector>

namespace dangine {

struct Quest {
    std::string id;
    std::string giver;    // dangine::Npc::id
    std::string title;
    std::string prerequisite; // flag needed before it is offered ("" = from the start)
    std::string goal;     // flag that means the job is done
    std::vector<std::string> offer, progress, done; // dialogue lines
    nlohmann::json reward = nlohmann::json::object(); // its "reward" object, for the game's StoryHooks::reward
    std::vector<std::pair<std::string, int>> items; // reward "items": names and counts
};

struct QuestBook {
    std::vector<Quest> quests;
    std::vector<std::string> idle; // fallback lines per NPC: "id|line"
};

bool loadQuests(QuestBook& book, const std::string& path);

// Talk to an NPC entity: starts its conversation (conversation.h: "<npc id>/talk" from
// assets/dialogue, else its quest lines or idle line), whose `quest` effect offers, progresses or
// completes the NPC's current quest at once. Returns that state change ("offered <id>",
// "completed <id>", "progress <id>", "idle").
std::string talkTo(Scene& scene, const QuestBook& book, EntityId npc);

// One quest step for an NPC without speaking (the conversation effect `quest`): the first quest it
// gives that is available and not yet done is offered, reported on, or handed in (flags, banner and
// rewards applied now). Appends what the giver says to `lines`. Returns as talkTo does.
std::string questStep(Scene& scene, const QuestBook& book, EntityId npc, std::vector<std::string>& lines);
// The NPC's line when it has nothing for the player (quests.json "idle"), or "".
std::string idleLine(const QuestBook& book, const std::string& npcId);
// Conversation effects `start <id>` / `finish <id>`: accept a quest (banner), or mark it done and
// hand out its reward. False if unknown or already in that state.
bool startQuest(Scene& scene, const QuestBook& book, const std::string& id);
bool finishQuest(Scene& scene, const QuestBook& book, const std::string& id);

// Quests in each state (for the HUD journal, watches and tests).
int questsDone(const Scene& scene, const QuestBook& book);
std::string questJournal(const Scene& scene, const QuestBook& book);

} // namespace dangine
