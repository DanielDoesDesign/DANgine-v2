#include <dangine/conversation.h>
#include <dangine/components.h>
#include <dangine/dangine.h>

#include <dangine/dialogue.h>
#include <dangine/quests.h>


#include <dangine/files.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <map>
#include <sstream>

namespace dangine {

using nlohmann::json;

namespace {

constexpr std::size_t kMaxChoices = 4;
constexpr float kLineHeight = 10.0f;
const glm::vec4 kChoiceColor{0.55f, 1.0f, 0.55f, 1.0f}; // the HUD's phosphor green
const glm::vec4 kPickColor{1.0f, 0.75f, 0.3f, 1.0f};    // amber

std::vector<std::string> strings(const json& node, const char* key) {
    std::vector<std::string> out;
    const json& v = node.value(key, json());
    if (v.is_string()) out.push_back(v.get<std::string>());
    if (v.is_array()) {
        for (const json& s : v) out.push_back(s.get<std::string>());
    }
    return out;
}

std::vector<std::string> words(const std::string& s) {
    std::istringstream in(s);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

std::map<std::string, int>& gameEffects() { // verb -> words
    static std::map<std::string, int> effects;
    return effects;
}

// Empty if `effect` is well formed, else why not.
std::string checkEffect(const std::string& effect) {
    const std::vector<std::string> w = words(effect);
    if (w.empty()) return "empty effect";
    const std::string& verb = w[0];
    if (const auto it = gameEffects().find(verb); it != gameEffects().end()) {
        const int n = it->second;
        return static_cast<int>(w.size()) == n ? "" : n == 1 ? verb + " takes no argument" : std::format("{} takes {} arguments", verb, n - 1);
    }
    if (verb == "quest") return w.size() == 1 ? "" : verb + " takes no argument";
    if (verb == "set" || verb == "clear" || verb == "start" || verb == "finish") {
        return w.size() == 2 ? "" : verb + " takes one argument";
    }
    if (verb == "give") return w.size() == 2 || w.size() == 3 ? "" : "give <item> [count]";
    std::string known = "set clear give start finish quest";
    for (const auto& [name, e] : gameEffects()) known += " " + name;
    return "unknown effect '" + verb + "' (" + known + ")";
}

EntityId findActive(const Scene& scene) {
    for (EntityId e : scene.registry.entities()) {
        if (scene.registry.has<Conversation>(e)) return e;
    }
    return kNoEntity;
}

Conversation* active(Scene& scene, EntityId* self = nullptr) {
    const EntityId e = findActive(scene);
    if (self) *self = e;
    return e ? scene.registry.get<Conversation>(e) : nullptr;
}

// Who `speaker` names: self, the player, an NPC by id, else the first entity of that kind.
EntityId resolveSpeaker(Scene& scene, EntityId self, const std::string& speaker) {
    if (speaker.empty() || speaker == "self") return self;
    if (speaker == "player") return scene.playerEntity;
    EntityId found = kNoEntity;
    scene.registry.each<Npc>([&](EntityId e, Npc& n) {
        if (!found && n.id == speaker) found = e;
    });
    if (found) return found;
    scene.registry.each<Name>([&](EntityId e, Name& n) {
        if (!found && n.kind == speaker) found = e;
    });
    return found;
}

std::string displayName(const Scene& scene, EntityId e, const std::string& speaker) {
    if (e == scene.playerEntity && e) return "You";
    if (const Npc* n = scene.registry.get<Npc>(e)) return n->name;
    return speaker.empty() || speaker == "self" ? "" : speaker;
}

// --- speaking: a node's lines go out together as one Speech (bubbles over the speaker, dialogue.h);
// a speaker that is not in the level gets them in the message log (scene.say), on a timer.

bool hasBubble(const Scene& scene, const Conversation& c) { return c.speaker && scene.registry.alive(c.speaker); }

void speak(Scene& scene, Conversation& c, const std::vector<std::string>& lines) {
    c.lastLine = lines.back();
    if (hasBubble(scene, c)) {
        SayOptions o;
        if (c.speaker != scene.playerEntity) o.name = c.speakerName;
        say(scene, c.speaker, lines, o);
        return;
    }
    c.wait = 0.0f;
    for (const std::string& line : lines) {
        if (scene.say) scene.say(c.speakerName.empty() ? line : std::format("{}: {}", c.speakerName, line));
        c.wait += speechHoldSeconds(line) + 1.0f;
    }
}

bool stillSpeaking(Scene& scene, const Conversation& c) {
    return hasBubble(scene, c) ? isSpeaking(scene, c.speaker) : c.wait > 0.0f;
}

void skipLine(Scene& scene, Conversation& c) {
    if (hasBubble(scene, c)) advanceSpeech(scene, c.speaker);
    else c.wait = 0.0f;
}

void silence(Scene& scene, const Conversation& c) {
    if ((c.speaking || !c.choices.empty()) && hasBubble(scene, c)) stopSpeaking(scene, c.speaker);
}

// While the player chooses, the question stays up (fully typed, not advancing).
void holdQuestion(Scene& scene, const Conversation& c) {
    if (c.lastLine.empty() || !hasBubble(scene, c)) return;
    SayOptions o;
    o.autoAdvance = false;
    if (c.speaker != scene.playerEntity) o.name = c.speakerName;
    say(scene, c.speaker, {c.lastLine}, o);
    if (Speech* s = scene.registry.get<Speech>(c.speaker)) s->typed = static_cast<float>(s->line.size());
}

// --- running

void applyEffect(Scene& scene, EntityId self, Conversation& c, const std::string& effect) {
    const std::vector<std::string> w = words(effect);
    if (w.empty()) return;
    const std::string& verb = w[0];
    const QuestBook* quests = c.quests ? c.quests : scene.quests;
    if (verb == "set" && w.size() > 1) scene.flags.insert(w[1]);
    else if (verb == "clear" && w.size() > 1) scene.flags.erase(w[1]);
    else if (verb == "give" && w.size() > 1) {
        const int count = w.size() > 2 ? std::atoi(w[2].c_str()) : 1;
        const std::string label = scene.story.give ? scene.story.give(scene, w[1], count) : std::string();
        if (!label.empty() && scene.say) scene.say(std::format("You receive {}.", label));
    } else if (verb == "start" && w.size() > 1 && quests) startQuest(scene, *quests, w[1]);
    else if (verb == "finish" && w.size() > 1 && quests) finishQuest(scene, *quests, w[1]);
    else if (gameEffects().contains(verb)) {
        if (scene.story.effect) scene.story.effect(scene, self, w);
    } else if (verb == "quest") {
        std::vector<std::string> lines;
        c.questResult = quests ? questStep(scene, *quests, self, lines) : "idle";
        const std::string state = c.questResult.substr(0, c.questResult.find(' '));
        c.local.insert("talk:" + state);
        c.pending.insert(c.pending.end(), lines.begin(), lines.end());
    } else {
        log::warn("conversation {}: bad effect '{}'", c.def.id, effect);
    }
}

// Enters node `i` (or the first after it whose conditions hold). False when that runs off the end.
bool enterNode(Scene& scene, EntityId self, Conversation& c, int i) {
    const int n = static_cast<int>(c.def.nodes.size());
    while (i >= 0 && i < n && !conditionsMet(c.def.nodes[static_cast<std::size_t>(i)].conditions, scene.flags, c.local)) ++i;
    if (i < 0 || i >= n) return false;
    c.node = i;
    const ConvoNode& node = c.def.nodes[static_cast<std::size_t>(i)];
    c.speaker = resolveSpeaker(scene, self, node.speaker);
    c.speakerName = displayName(scene, c.speaker, node.speaker);
    c.pending.clear();
    c.choices.clear();
    c.highlight = 0;
    for (const std::string& e : node.effects) applyEffect(scene, self, c, e);
    c.pending.insert(c.pending.end(), node.lines.begin(), node.lines.end());
    return true;
}

// Goes to `target` ("end", "" = the node after `from`, or a node id). False when the conversation ends.
bool goTo(Scene& scene, EntityId self, Conversation& c, const std::string& target, int from) {
    if (target == "end") return false;
    const int i = target.empty() ? from + 1 : c.def.find(target);
    return enterNode(scene, self, c, i);
}

// Runs until something must be waited for. False when the conversation is over.
bool step(Scene& scene, EntityId self, Conversation& c) {
    for (int guard = 0; guard < 256; ++guard) { // a goto loop without lines must not hang the game
        if (c.speaking) {
            if (stillSpeaking(scene, c)) return true;
            c.speaking = false;
        }
        if (!c.pending.empty()) {
            speak(scene, c, c.pending);
            c.pending.clear();
            c.speaking = true;
            return true;
        }
        if (!c.choices.empty()) return true;
        if (c.node < 0) {
            if (!enterNode(scene, self, c, 0)) return false;
            continue;
        }
        const ConvoNode& node = c.def.nodes[static_cast<std::size_t>(c.node)];
        for (std::size_t k = 0; k < node.choices.size(); ++k) {
            if (conditionsMet(node.choices[k].conditions, scene.flags, c.local)) c.choices.push_back(static_cast<int>(k));
        }
        if (!c.choices.empty()) {
            holdQuestion(scene, c);
            return true;
        }
        if (!goTo(scene, self, c, node.next, c.node)) return false;
    }
    log::warn("conversation {}: no line in 256 steps (a goto loop?)", c.def.id);
    return false;
}

void finish(Scene& scene, EntityId self) {
    if (Conversation* c = scene.registry.get<Conversation>(self)) silence(scene, *c);
    scene.registry.remove<Conversation>(self);
}

// Starts `def` on `self`; the quest outcome is copied out before a conversation that ends at once is gone.
bool begin(Scene& scene, EntityId self, ConversationDef def, const QuestBook* quests, float leash, std::string* questResult) {
    if (!self || !scene.registry.alive(self)) {
        log::warn("conversation {}: no speaker entity", def.id);
        return false;
    }
    endConversation(scene);
    Conversation& c = scene.registry.add<Conversation>(self);
    c.def = std::move(def);
    c.quests = quests;
    c.leash = leash;
    log::info("conversation {} started", c.def.id);
    const bool running = step(scene, self, c);
    if (questResult) *questResult = c.questResult;
    if (!running) finish(scene, self);
    return true;
}

} // namespace

void addConversationEffect(const std::string& verb, int words) { gameEffects()[verb] = words; }

int ConversationDef::find(const std::string& nodeId) const {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].id == nodeId) return static_cast<int>(i);
    }
    return -1;
}

const ConversationDef* ConversationBook::find(const std::string& id) const {
    const auto it = conversations.find(id);
    return it == conversations.end() ? nullptr : &it->second;
}

bool parseConversations(ConversationBook& book, const std::string& file, const std::string& text, std::string& error) {
    std::map<std::string, ConversationDef> parsed;
    try {
        const json j = json::parse(text);
        if (!j.is_object()) {
            error = "expected an object of conversations";
            return false;
        }
        for (const auto& [name, list] : j.items()) {
            ConversationDef def;
            def.id = file + "/" + name;
            if (!list.is_array()) {
                error = def.id + ": expected a list of nodes";
                return false;
            }
            for (const json& n : list) {
                if (!n.is_object()) {
                    error = def.id + ": a node must be an object";
                    return false;
                }
                ConvoNode node;
                node.id = n.value("id", "");
                node.speaker = n.value("speaker", "");
                node.lines = strings(n, "say");
                node.conditions = strings(n, "if");
                node.effects = strings(n, "do");
                node.next = n.value("goto", "");
                for (const json& ch : n.value("choices", json::array())) {
                    ConvoChoice choice;
                    choice.text = ch.at("text").get<std::string>();
                    choice.next = ch.value("goto", "");
                    choice.conditions = strings(ch, "if");
                    choice.effects = strings(ch, "do");
                    node.choices.push_back(std::move(choice));
                }
                def.nodes.push_back(std::move(node));
            }
            // Check the links and effects now, not when a player happens to reach them.
            const auto badLink = [&](const std::string& target) { return !target.empty() && target != "end" && def.find(target) < 0; };
            for (std::size_t i = 0; i < def.nodes.size(); ++i) {
                const ConvoNode& node = def.nodes[i];
                const std::string where = std::format("{} node {}", def.id, node.id.empty() ? std::to_string(i) : node.id);
                if (node.choices.size() > kMaxChoices) {
                    error = where + ": at most 4 choices";
                    return false;
                }
                if (badLink(node.next)) {
                    error = where + ": goto '" + node.next + "' is not a node";
                    return false;
                }
                std::vector<std::string> effects = node.effects;
                for (const ConvoChoice& ch : node.choices) {
                    if (badLink(ch.next)) {
                        error = where + ": choice goto '" + ch.next + "' is not a node";
                        return false;
                    }
                    effects.insert(effects.end(), ch.effects.begin(), ch.effects.end());
                }
                for (const std::string& e : effects) {
                    if (const std::string why = checkEffect(e); !why.empty()) {
                        error = where + ": " + why;
                        return false;
                    }
                }
            }
            parsed[def.id] = std::move(def);
        }
    } catch (const json::exception& e) {
        error = e.what();
        return false;
    }
    for (auto& [id, def] : parsed) book.conversations[id] = std::move(def);
    return true;
}

bool loadConversations(ConversationBook& book, const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path folder = fs::path(executableDir()) / dir;
    if (!fs::is_directory(folder, ec)) return false;
    for (const fs::directory_entry& f : fs::directory_iterator(folder, ec)) {
        if (f.path().extension() != ".json") continue;
        const std::string stem = f.path().stem().string();
        bool ok = false;
        const std::string text = readTextAsset(dir + "/" + f.path().filename().string(), &ok);
        std::string error;
        if (!ok || !parseConversations(book, stem, text, error)) {
            log::error("conversations: {}/{}.json: {}", dir, stem, ok ? error : "unreadable");
        }
    }
    return true;
}

bool conditionsMet(const std::vector<std::string>& conditions, const std::set<std::string>& flags,
                   const std::set<std::string>& local) {
    for (const std::string& c : conditions) {
        const bool negate = c.starts_with('!');
        const std::string flag = negate ? c.substr(1) : c;
        const bool set = flags.contains(flag) || local.contains(flag);
        if (set == negate) return false;
    }
    return true;
}

bool startConversation(Scene& scene, EntityId self, const std::string& id) {
    const ConversationDef* def = scene.conversations ? scene.conversations->find(id) : nullptr;
    if (!def) {
        log::warn("conversation {}: unknown", id);
        return false;
    }
    return begin(scene, self, *def, nullptr, 0.0f, nullptr);
}

bool startConversation(Scene& scene, EntityId self, ConversationDef def) {
    return begin(scene, self, std::move(def), nullptr, 0.0f, nullptr);
}

bool conversationActive(const Scene& scene) { return scene.registry.count<Conversation>() > 0; }

void endConversation(Scene& scene) {
    std::vector<EntityId> talking;
    for (EntityId e : scene.registry.entities()) {
        if (scene.registry.has<Conversation>(e)) talking.push_back(e);
    }
    for (EntityId e : talking) finish(scene, e);
}

std::string talkConversation(Scene& scene, EntityId npc, const QuestBook& book) {
    const Npc* n = scene.registry.get<Npc>(npc);
    const std::string id = n ? n->id : "";
    ConversationDef def;
    if (const ConversationDef* file = scene.conversations ? scene.conversations->find(id + "/talk") : nullptr) {
        def = *file;
    } else { // no file: the quest lines, else the idle line from quests.json
        def.id = id + "/talk (quests.json)";
        ConvoNode quest;
        quest.effects = {"quest"};
        def.nodes.push_back(quest);
        if (const std::string idle = idleLine(book, id); !idle.empty()) {
            ConvoNode node;
            node.conditions = {"talk:idle"};
            node.lines = {idle};
            def.nodes.push_back(node);
        }
    }
    const Interactable* it = scene.registry.get<Interactable>(npc);
    std::string result = "idle";
    begin(scene, npc, std::move(def), &book, (it ? it->radius : 2.4f) + 2.5f, &result);
    return result;
}

bool pickChoice(Scene& scene, int index) {
    EntityId self = kNoEntity;
    Conversation* c = active(scene, &self);
    if (!c || index < 0 || index >= static_cast<int>(c->choices.size())) return false;
    const ConvoNode& node = c->def.nodes[static_cast<std::size_t>(c->node)];
    const ConvoChoice choice = node.choices[static_cast<std::size_t>(c->choices[static_cast<std::size_t>(index)])];
    const int from = c->node;
    silence(scene, *c); // the held question
    c->choices.clear();
    c->lastLine.clear();
    for (const std::string& e : choice.effects) applyEffect(scene, self, *c, e);
    if (!goTo(scene, self, *c, choice.next, from) || !step(scene, self, *c)) finish(scene, self);
    return true;
}

void moveChoice(Scene& scene, int delta) {
    Conversation* c = active(scene);
    if (!c || c->choices.empty()) return;
    const int n = static_cast<int>(c->choices.size());
    c->highlight = ((c->highlight + delta) % n + n) % n;
}

std::string conversationUse(Scene& scene) {
    Conversation* c = active(scene);
    if (!c) return "no conversation";
    if (!c->choices.empty()) {
        const int pick = c->highlight;
        pickChoice(scene, pick);
        return std::format("picked {}", pick + 1);
    }
    if (c->speaking) skipLine(scene, *c);
    return "next line";
}

int conversationChoices(const Scene& scene) {
    const EntityId e = findActive(scene);
    const Conversation* c = e ? scene.registry.get<Conversation>(e) : nullptr;
    return c ? static_cast<int>(c->choices.size()) : 0;
}

void conversationSystem(Scene& scene, float dt) {
    EntityId self = kNoEntity;
    Conversation* c = active(scene, &self);
    if (!c) return;
    c->wait -= dt;
    if (c->leash > 0.0f) {
        const Transform* me = scene.registry.get<Transform>(scene.playerEntity);
        const Transform* them = scene.registry.get<Transform>(self);
        if (me && them && std::hypot(me->position.x - them->position.x, me->position.z - them->position.z) > c->leash) {
            return finish(scene, self);
        }
    }
    if (!step(scene, self, *c)) finish(scene, self);
}

void drawConversation(const Scene& scene, const Canvas2D& r) {
    const EntityId self = findActive(scene);
    const Conversation* c = self ? scene.registry.get<Conversation>(self) : nullptr;
    if (!c || c->choices.empty()) return;
    const ConvoNode& node = c->def.nodes[static_cast<std::size_t>(c->node)];
    std::vector<std::string> rows;
    float width = 0.0f;
    for (std::size_t i = 0; i < c->choices.size(); ++i) {
        rows.push_back(std::format("{}  {}", i + 1, node.choices[static_cast<std::size_t>(c->choices[i])].text));
        width = std::max(width, textWidth(rows.back()));
    }
    const float w = std::floor(r.size().x), h = std::floor(r.size().y);
    const float bw = width + 14.0f, bh = kLineHeight * static_cast<float>(rows.size()) + 6.0f;
    const float x = std::floor((w - bw) / 2), y = std::floor(h - 64.0f - bh);
    r.drawRect(x, y, bw, bh, {0.03f, 0.03f, 0.05f, 0.85f});
    r.drawRect(x, y, bw, 1, kPickColor);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const bool lit = static_cast<int>(i) == c->highlight;
        const float ly = y + 4.0f + kLineHeight * static_cast<float>(i);
        if (lit) r.drawRect(x + 1, ly - 1, bw - 2, kLineHeight, {kPickColor.r, kPickColor.g, kPickColor.b, 0.18f});
        r.drawText(x + 8, ly + 1, rows[i], {0.0f, 0.0f, 0.0f, 0.8f});
        r.drawText(x + 7, ly, rows[i], lit ? kPickColor : kChoiceColor);
    }
}

void registerConversationCommands(Scene& scene) {
    Scene* g = &scene;
    watch("sb_convo_node", [g] {
        const EntityId e = findActive(*g);
        const Conversation* c = e ? g->registry.get<Conversation>(e) : nullptr;
        return c ? static_cast<double>(c->node) : -1.0;
    }, "conversation: node being spoken (-1 none)");
    watch("sb_convo_choices", [g] { return static_cast<double>(conversationChoices(*g)); },
                   "conversation: choices on show");
    console().addCommand(
        "convo",
        "convo [start <id> [who] | pick <n> | next | end | list]: run a conversation (assets/dialogue); "
        "who: player, an NPC id or kind (default: the NPC named by the id's file)",
        [g](const Console::Args& a, std::string& out) {
            const std::string verb = a.size() > 1 ? a[1] : "";
            if (verb == "list") {
                if (g->conversations) {
                    for (const auto& [id, def] : g->conversations->conversations) out += std::format("{} ({} nodes)\n", id, def.nodes.size());
                }
                return;
            }
            if (verb == "start" && a.size() > 2) {
                const std::string& id = a[2];
                const std::string who = a.size() > 3 ? a[3] : id.substr(0, id.find('/'));
                EntityId self = resolveSpeaker(*g, kNoEntity, who);
                if (!self) self = g->playerEntity;
                out += startConversation(*g, self, id) ? "started\n" : "unknown conversation (convo list)\n";
                return;
            }
            if (verb == "pick" && a.size() > 2) {
                out += pickChoice(*g, std::atoi(a[2].c_str()) - 1) ? "picked\n" : "no such choice\n";
                return;
            }
            if (verb == "next") {
                out += conversationUse(*g) + "\n";
                return;
            }
            if (verb == "end") {
                endConversation(*g);
                out += "ended\n";
                return;
            }
            const EntityId e = findActive(*g);
            const Conversation* c = e ? g->registry.get<Conversation>(e) : nullptr;
            if (!c) {
                out += "no conversation\n";
                return;
            }
            const ConvoNode& node = c->def.nodes[static_cast<std::size_t>(std::max(c->node, 0))];
            out += std::format("{} node {}{} speaker {} quest '{}'\n", c->def.id, c->node,
                               node.id.empty() ? "" : " (" + node.id + ")", c->speakerName, c->questResult);
            for (std::size_t i = 0; i < c->choices.size(); ++i) {
                out += std::format("  {}{} {}\n", i + 1, static_cast<int>(i) == c->highlight ? "*" : ".",
                                   node.choices[static_cast<std::size_t>(c->choices[i])].text);
            }
        });
}

} // namespace dangine
