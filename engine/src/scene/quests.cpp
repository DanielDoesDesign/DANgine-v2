#include <dangine/quests.h>
#include <dangine/components.h>
#include <dangine/dangine.h>

#include <dangine/conversation.h>

#include <dangine/files.h>
#include <nlohmann/json.hpp>

#include <format>

namespace dangine {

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

bool has(const Scene& scene, const std::string& flag) { return flag.empty() || scene.flags.contains(flag); }

} // namespace

bool loadQuests(QuestBook& book, const std::string& path) {
    bool ok = false;
    const std::string text = readTextAsset(path, &ok);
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
            quest.reward = reward;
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
        log::error("quests: {}: {}", path, e.what());
        return false;
    }
    return true;
}

namespace {

const Quest* findQuest(const QuestBook& book, const std::string& id) {
    for (const Quest& q : book.quests) {
        if (q.id == id) return &q;
    }
    return nullptr;
}

void banner(Scene& scene, const std::string& title, const std::string& sub) {
    if (scene.story.banner) scene.story.banner(title, sub);
}

void reward(Scene& scene, const Quest& q) {
    banner(scene, q.title, "Quest complete");
    if (scene.story.reward) scene.story.reward(scene, q);
}

} // namespace

std::string questStep(Scene& scene, const QuestBook& book, EntityId npcEntity, std::vector<std::string>& said) {
    const Npc* npc = scene.registry.get<Npc>(npcEntity);
    if (!npc) return "idle";
    // The NPC's first quest that is available and not yet rewarded drives the conversation.
    for (const Quest& q : book.quests) {
        if (q.giver != npc->id || !has(scene, q.prerequisite)) continue;
        const std::string accepted = "quest:" + q.id + ":accepted", done = "quest:" + q.id + ":done";
        if (scene.flags.contains(done)) continue;
        if (!scene.flags.contains(accepted)) {
            scene.flags.insert(accepted);
            said.insert(said.end(), q.offer.begin(), q.offer.end());
            banner(scene, q.title, "New quest");
            return "offered " + q.id;
        }
        if (!has(scene, q.goal)) {
            if (q.progress.empty()) said.push_back("Well? Go on.");
            said.insert(said.end(), q.progress.begin(), q.progress.end());
            return "progress " + q.id;
        }
        scene.flags.insert(done);
        said.insert(said.end(), q.done.begin(), q.done.end());
        reward(scene, q);
        return "completed " + q.id;
    }
    return "idle";
}

std::string idleLine(const QuestBook& book, const std::string& npcId) {
    for (const std::string& l : book.idle) {
        if (l.starts_with(npcId + "|")) return l.substr(npcId.size() + 1);
    }
    return "";
}

bool startQuest(Scene& scene, const QuestBook& book, const std::string& id) {
    const Quest* q = findQuest(book, id);
    if (!q || !scene.flags.insert("quest:" + id + ":accepted").second) return false;
    banner(scene, q->title, "New quest");
    return true;
}

bool finishQuest(Scene& scene, const QuestBook& book, const std::string& id) {
    const Quest* q = findQuest(book, id);
    if (!q || !scene.flags.insert("quest:" + id + ":done").second) return false;
    scene.flags.insert("quest:" + id + ":accepted");
    reward(scene, *q);
    return true;
}

std::string talkTo(Scene& scene, const QuestBook& book, EntityId npcEntity) {
    const Npc* npc = scene.registry.get<Npc>(npcEntity);
    if (!npc) return "idle";
    return talkConversation(scene, npcEntity, book);
}

int questsDone(const Scene& scene, const QuestBook& book) {
    int n = 0;
    for (const Quest& q : book.quests) n += scene.flags.contains("quest:" + q.id + ":done") ? 1 : 0;
    return n;
}

std::string questJournal(const Scene& scene, const QuestBook& book) {
    std::string out;
    for (const Quest& q : book.quests) {
        const bool done = scene.flags.contains("quest:" + q.id + ":done");
        const bool accepted = scene.flags.contains("quest:" + q.id + ":accepted");
        const char* state = done ? "done" : accepted ? (has(scene, q.goal) ? "ready to hand in" : "active") : "not started";
        out += std::format("{:<10} {:<28} {}\n", q.id, q.title, state);
    }
    return out;
}

} // namespace dangine
