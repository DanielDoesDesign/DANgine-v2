#include "quests.h"

#include "dialogue.h"
#include "hud.h"
#include "progression.h"
#include "town.h"

#include <dangine/files.h>
#include <nlohmann/json.hpp>

#include <format>

using nlohmann::json;

namespace {

std::vector<std::string> lines(const json& j, const char* key) {
    std::vector<std::string> out;
    const json& v = j.value(key, json());
    if (v.is_string()) out.push_back(v.get<std::string>());
    if (v.is_array()) {
        for (const json& s : v) out.push_back(s.get<std::string>());
    }
    return out;
}

bool has(const GameContext& ctx, const std::string& flag) { return flag.empty() || ctx.flags.contains(flag); }

// In a speech bubble over the NPC (dialogue.h); each line also goes to the HUD log as it starts.
void say(GameContext& ctx, dangine::Entity npc, const std::string& speaker, const std::vector<std::string>& text) {
    ::say(ctx, npc, text, {.name = speaker, .log = true});
}

} // namespace

bool loadQuests(QuestBook& book, const std::string& path) {
    bool ok = false;
    const std::string text = dangine::readTextAsset(path, &ok);
    if (!ok) return false;
    try {
        const json j = json::parse(text);
        for (const json& q : j.value("quests", json::array())) {
            Quest quest;
            quest.id = q.at("id");
            quest.giver = q.at("giver");
            quest.title = q.value("title", quest.id);
            quest.prerequisite = q.value("requires", "");
            quest.goal = q.value("goal", "");
            quest.offer = lines(q, "offer");
            quest.progress = lines(q, "progress");
            quest.done = lines(q, "done");
            const json& reward = q.value("reward", json::object());
            quest.xp = reward.value("xp", 0);
            quest.gems = reward.value("gems", 0);
            for (const json& item : reward.value("items", json::array())) {
                quest.items.emplace_back(item.at(0).get<std::string>(), item.at(1).get<int>());
            }
            book.quests.push_back(std::move(quest));
        }
        const json idle = j.value("idle", json::object()); // keep it alive: .items() is a view
        for (const auto& [npc, line] : idle.items()) {
            book.idle.push_back(npc + "|" + line.get<std::string>());
        }
    } catch (const json::exception& e) {
        dangine::log::error("sandbox: {}: {}", path, e.what());
        return false;
    }
    return true;
}

std::string talkTo(GameContext& ctx, const QuestBook& book, dangine::Entity npcEntity) {
    const Npc* npc = ctx.registry.get<Npc>(npcEntity);
    if (!npc) return "idle";
    // The NPC's first quest that is available and not yet rewarded drives the conversation.
    for (const Quest& q : book.quests) {
        if (q.giver != npc->id || !has(ctx, q.prerequisite)) continue;
        const std::string accepted = "quest:" + q.id + ":accepted", done = "quest:" + q.id + ":done";
        if (ctx.flags.contains(done)) continue;
        if (!ctx.flags.contains(accepted)) {
            ctx.flags.insert(accepted);
            say(ctx, npcEntity, npc->name, q.offer);
            ctx.hud->banner(q.title, "New quest");
            return "offered " + q.id;
        }
        if (!has(ctx, q.goal)) {
            say(ctx, npcEntity, npc->name, q.progress.empty() ? std::vector<std::string>{"Well? Go on."} : q.progress);
            return "progress " + q.id;
        }
        ctx.flags.insert(done);
        say(ctx, npcEntity, npc->name, q.done);
        ctx.hud->banner(q.title, "Quest complete");
        if (Inventory* inv = ctx.registry.get<Inventory>(ctx.playerEntity); inv && q.gems > 0) {
            inv->gems += q.gems;
            ctx.hud->message(std::format("You receive {} gems.", q.gems));
        }
        for (const auto& [item, count] : q.items) {
            if (giveItem(ctx, item, count)) ctx.hud->message(std::format("You receive {}.", itemLabel(item, count)));
        }
        giveXp(ctx, q.xp, q.title);
        return "completed " + q.id;
    }
    for (const std::string& l : book.idle) {
        if (l.starts_with(npc->id + "|")) {
            say(ctx, npcEntity, npc->name, {l.substr(npc->id.size() + 1)});
            break;
        }
    }
    return "idle";
}

int questsDone(const GameContext& ctx, const QuestBook& book) {
    int n = 0;
    for (const Quest& q : book.quests) n += ctx.flags.contains("quest:" + q.id + ":done") ? 1 : 0;
    return n;
}

std::string questJournal(const GameContext& ctx, const QuestBook& book) {
    std::string out;
    for (const Quest& q : book.quests) {
        const bool done = ctx.flags.contains("quest:" + q.id + ":done");
        const bool accepted = ctx.flags.contains("quest:" + q.id + ":accepted");
        const char* state = done ? "done" : accepted ? (has(ctx, q.goal) ? "ready to hand in" : "active") : "not started";
        out += std::format("{:<10} {:<28} {}\n", q.id, q.title, state);
    }
    return out;
}
