#pragma once
// People and quests. The world remembers facts as flags ("cleared:crypt", "quest:crypt:done");
// quests (assets/quests.json) are offered by an NPC once their "requires" flag is set, and
// complete when their `goal` flag is set (usually by a dungeon's boss dying). Talking to the
// giver again hands out the reward. Dungeon doors can be Sealed until a flag is set.
#include "game_context.h"

#include <string>
#include <vector>

struct Quest {
    std::string id;
    std::string giver;    // Npc::id
    std::string title;
    std::string prerequisite; // flag needed before it is offered ("" = from the start)
    std::string goal;     // flag that means the job is done
    std::vector<std::string> offer, progress, done; // dialogue lines
    int xp = 0;
    int gems = 0;
    std::vector<std::pair<std::string, int>> items; // giveItem names and counts
};

struct QuestBook {
    std::vector<Quest> quests;
    std::vector<std::string> idle; // fallback lines per NPC: "id|line"
};

bool loadQuests(QuestBook& book, const std::string& path);

// Talk to an NPC entity: offers, progress or completion of its current quest, else an idle line.
// Returns the state change ("offered <id>", "completed <id>", "progress <id>", "idle").
std::string talkTo(GameContext& ctx, const QuestBook& book, dangine::Entity npc);

// Quests in each state (for the HUD journal, watches and tests).
int questsDone(const GameContext& ctx, const QuestBook& book);
std::string questJournal(const GameContext& ctx, const QuestBook& book);
