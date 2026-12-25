#include "dialogue.h"

#include "hud.h"
#include <dangine/player.h>

#include <dangine/speech_bubble.h>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;

namespace {
constexpr float kTypeRate = 40.0f;     // characters per second
constexpr float kFadeRate = 6.0f;      // visibility change per second
constexpr float kFullDistance = 11.0f; // fully opaque up to here (metres from the eye)
constexpr float kMaxDistance = 18.0f;  // not shown past here

// Is the segment from `eye` to `head` clear of the level (collision boxes, terrain)? The last
// `ignoreEnd` metres are not checked: the speaker's own solid box sits there.
bool clearView(const GameContext& ctx, const glm::vec3& eye, const glm::vec3& head, float ignoreEnd = 0.7f) {
    const glm::vec3 d = head - eye;
    const float len = glm::length(d);
    if (len < 1e-3f) return true;
    const float limit = (len - ignoreEnd) / len; // segment parameter we test up to
    if (limit <= 0.0f) return true;
    {
        const glm::vec3 inv{1.0f / (d.x != 0.0f ? d.x : 1e-9f), 1.0f / (d.y != 0.0f ? d.y : 1e-9f),
                            1.0f / (d.z != 0.0f ? d.z : 1e-9f)};
        for (const dangine::AABB& b : ctx.scene.world.collision.boxes()) {
            const glm::vec3 t0 = (b.min - eye) * inv, t1 = (b.max - eye) * inv;
            const glm::vec3 lo = glm::min(t0, t1), hi = glm::max(t0, t1);
            const float enter = std::max({lo.x, lo.y, lo.z}), exit = std::min({hi.x, hi.y, hi.z});
            if (enter <= exit && exit > 0.0f && enter > 0.0f && enter < limit) return false; // eye inside: ignore
        }
    }
    if (ctx.scene.world.terrain) {
        const int steps = static_cast<int>(len * limit);
        for (int i = 1; i < steps; ++i) {
            const glm::vec3 p = eye + d * (static_cast<float>(i) / len);
            if (ctx.scene.world.terrain->heightAt(p.x, p.z) > p.y + 0.1f) return false;
        }
    }
    return true;
}

// Bubble anchor height from what the entity looks like.
float defaultHeight(const GameContext& ctx, Entity e) {
    if (const dangine::SpriteVisual* s = ctx.scene.registry.get<dangine::SpriteVisual>(e)) return s->lift + s->size.y + 0.1f;
    return 2.1f;
}

void startLine(GameContext& ctx, Speech& s, std::string line) {
    s.line = std::move(line);
    s.typed = 0.0f;
    s.hold = 0.0f;
    ++s.spoken;
    if (s.log && ctx.hud) ctx.hud->message(s.name.empty() ? s.line : std::format("{}: {}", s.name, s.line));
}

// The next queued line, or false when there is none.
bool nextLine(GameContext& ctx, Speech& s) {
    if (s.queue.empty()) return false;
    std::string l = std::move(s.queue.front());
    s.queue.erase(s.queue.begin());
    startLine(ctx, s, std::move(l));
    return true;
}

dangine::BubbleStyle npcStyle() { return {}; }

dangine::BubbleStyle playerStyle() { // subtitles: no tail, a cooler paper
    dangine::BubbleStyle st;
    st.tail = false;
    st.fill = {0.86f, 0.90f, 0.96f, 1.0f};
    st.maxWidthFraction = 0.6f;
    st.maxTextWidth = 220.0f;
    return st;
}
} // namespace

float speechHoldSeconds(const std::string& line) {
    return std::clamp(1.4f + 0.05f * static_cast<float>(line.size()), 1.8f, 6.0f);
}

void say(GameContext& ctx, Entity entity, const std::vector<std::string>& lines, const SayOptions& options) {
    if (entity == dangine::kNoEntity || !ctx.scene.registry.alive(entity)) return;
    std::vector<std::string> todo;
    for (const std::string& l : lines) {
        if (!l.empty()) todo.push_back(l);
    }
    if (todo.empty()) return;
    Speech* existing = ctx.scene.registry.get<Speech>(entity);
    if (options.queue && existing) {
        existing->queue.insert(existing->queue.end(), todo.begin(), todo.end());
        return;
    }
    Speech s;
    s.name = options.name;
    if (s.name.empty() && entity != ctx.scene.playerEntity) {
        if (const Npc* npc = ctx.scene.registry.get<Npc>(entity)) s.name = npc->name;
    }
    s.holdFor = options.seconds;
    s.autoAdvance = options.autoAdvance;
    s.log = options.log;
    s.height = options.height > 0.0f ? options.height : defaultHeight(ctx, entity);
    s.visibility = existing ? existing->visibility : 0.0f;
    s.queue.assign(todo.begin() + 1, todo.end());
    startLine(ctx, s, todo.front());
    ctx.scene.registry.add<Speech>(entity, std::move(s));
}

void sayLine(GameContext& ctx, Entity entity, const std::string& text, float seconds) {
    say(ctx, entity, {text}, {.seconds = seconds});
}

bool isSpeaking(const GameContext& ctx, Entity entity) { return ctx.scene.registry.has<Speech>(entity); }

void stopSpeaking(GameContext& ctx, Entity entity) { ctx.scene.registry.remove<Speech>(entity); }

bool advanceSpeech(GameContext& ctx, Entity entity) {
    Speech* s = ctx.scene.registry.get<Speech>(entity);
    if (!s) return false;
    if (s->typed < static_cast<float>(s->line.size())) {
        s->typed = static_cast<float>(s->line.size());
        return true;
    }
    if (!nextLine(ctx, *s)) ctx.scene.registry.remove<Speech>(entity);
    return true;
}

void dialogueSystem(GameContext& ctx, float dt) {
    std::vector<Entity> done;
    const glm::vec3 eye = ctx.scene.player ? ctx.scene.player->camera().position : glm::vec3(0.0f);
    ctx.scene.registry.each<Speech>([&](Entity e, Speech& s) {
        const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e);
        const bool isPlayer = e == ctx.scene.playerEntity;
        if (!t && !isPlayer) { // nothing to stand over
            done.push_back(e);
            return;
        }
        const float len = static_cast<float>(s.line.size());
        if (s.typed < len) {
            s.typed = std::min(len, s.typed + kTypeRate * dt);
        } else {
            s.hold += dt;
            const float holdFor = s.holdFor > 0.0f ? s.holdFor : speechHoldSeconds(s.line);
            if (s.autoAdvance && s.hold >= holdFor && !nextLine(ctx, s)) done.push_back(e);
        }
        // Visibility: in range and in plain view (the player's own subtitles always show).
        float target = 1.0f;
        if (!isPlayer) {
            const glm::vec3 head = t->position + glm::vec3(0.0f, s.height, 0.0f);
            const float dist = glm::length(head - eye);
            target = std::clamp((kMaxDistance - dist) / (kMaxDistance - kFullDistance), 0.0f, 1.0f);
            if (target > 0.0f && !clearView(ctx, eye, head)) target = 0.0f;
        }
        const float step = kFadeRate * dt;
        s.visibility = s.visibility < target ? std::min(target, s.visibility + step) : std::max(target, s.visibility - step);
    });
    for (Entity e : done) ctx.scene.registry.remove<Speech>(e);
}

int drawDialogue(GameContext& ctx, dangine::Renderer& r, const dangine::Camera& camera) {
    const glm::vec2 canvas = glm::floor(r.uiSize());
    const glm::vec4 rect{0.0f, 0.0f, canvas.x, canvas.y};
    struct Item {
        const Speech* speech;
        glm::vec2 anchor;
        float depth;
        dangine::BubbleLayout layout;
    };
    std::vector<Item> items;
    const Speech* mine = nullptr;
    ctx.scene.registry.each<Speech>([&](Entity e, Speech& s) {
        if (e == ctx.scene.playerEntity) {
            mine = &s;
            return;
        }
        const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e);
        if (!t || s.visibility <= 0.0f) return;
        Item it{&s, {}, 0.0f, {}};
        dangine::projectToCanvas(camera, rect, t->position + glm::vec3(0.0f, s.height, 0.0f), it.anchor, &it.depth);
        if (it.depth <= 0.0f) it.depth = glm::length(t->position - camera.position); // behind: by distance
        items.push_back(std::move(it));
    });
    // Place nearest first, nudging each bubble up above any already placed that it overlaps.
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.depth < b.depth; });
    const dangine::BubbleStyle style = npcStyle();
    std::vector<glm::vec4> placed; // x, y, w, h
    for (Item& it : items) {
        float raise = 0.0f;
        for (int tries = 0; tries < 8; ++tries) {
            it.layout = dangine::layoutSpeechBubble(it.anchor, it.speech->line, it.speech->name, canvas, style, raise);
            const glm::vec2 p = it.layout.boxPos, sz = it.layout.boxSize;
            float need = 0.0f;
            for (const glm::vec4& o : placed) {
                if (p.x < o.x + o.z + 1 && o.x < p.x + sz.x + 1 && p.y < o.y + o.w + 1 && o.y < p.y + sz.y + 1) {
                    need = std::max(need, p.y + sz.y - o.y + 2.0f);
                }
            }
            if (need <= 0.0f) break;
            raise += need;
        }
        placed.push_back({it.layout.boxPos, it.layout.boxSize});
    }
    for (auto it = items.rbegin(); it != items.rend(); ++it) { // far to near: the nearest on top
        dangine::drawSpeechBubble(r, it->layout, style, static_cast<std::size_t>(it->speech->typed), it->speech->visibility);
    }
    if (mine) { // the player: a subtitle above the message log
        const dangine::BubbleStyle sub = playerStyle();
        const auto layout = dangine::layoutSpeechBubble({std::floor(canvas.x * 0.5f), canvas.y - 64.0f}, mine->line,
                                                        mine->name, canvas, sub);
        dangine::drawSpeechBubble(r, layout, sub, static_cast<std::size_t>(mine->typed), 1.0f);
    }
    return static_cast<int>(items.size()) + (mine ? 1 : 0);
}

Entity findSpeaker(GameContext& ctx, const std::string& who) {
    if (who == "player" || who == "me") return ctx.scene.playerEntity;
    if (!who.empty() && std::all_of(who.begin(), who.end(), [](char c) { return c >= '0' && c <= '9'; })) {
        const Entity e = static_cast<Entity>(std::stoul(who));
        return ctx.scene.registry.alive(e) ? e : dangine::kNoEntity;
    }
    const glm::vec3 eye = ctx.scene.player ? ctx.scene.player->camera().position : glm::vec3(0.0f);
    Entity best = dangine::kNoEntity;
    float bestDist = 1e30f;
    for (Entity e : ctx.scene.registry.entities()) {
        const Npc* npc = ctx.scene.registry.get<Npc>(e);
        const dangine::Name* name = ctx.scene.registry.get<dangine::Name>(e);
        const dangine::Transform* t = ctx.scene.registry.get<dangine::Transform>(e);
        if (!t || !((npc && npc->id == who) || (name && name->kind == who))) continue;
        const float d = glm::length(t->position - eye);
        if (d < bestDist) best = e, bestDist = d;
    }
    return best;
}

void addDialogueCommands(GameContext& ctx) {
    using dangine::Console;
    GameContext* c = &ctx;
    dangine::console().addCommand(
        "speak", "speak <who> [text]: a speech bubble over player / entity number / nearest npc id or prefab kind "
                 "(no text: stop; no args: list speakers); '|' separates lines",
        [c](const Console::Args& a, std::string& out) {
            if (a.size() < 2) {
                c->scene.registry.each<Speech>([&](Entity e, Speech& s) {
                    out += std::format("#{} {}: \"{}\" ({} queued)\n", e, s.name, s.line, s.queue.size());
                });
                if (out.empty()) out += "nobody is speaking\n";
                return;
            }
            const Entity e = findSpeaker(*c, a[1]);
            if (e == dangine::kNoEntity) {
                out += "no such speaker\n";
                return;
            }
            if (a.size() == 2) {
                stopSpeaking(*c, e);
                out += "stopped\n";
                return;
            }
            std::string text;
            for (std::size_t i = 2; i < a.size(); ++i) text += (i > 2 ? " " : "") + a[i];
            std::vector<std::string> lines;
            for (std::size_t start = 0;;) {
                const std::size_t bar = text.find('|', start);
                std::string l = text.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
                while (!l.empty() && l.front() == ' ') l.erase(0, 1);
                while (!l.empty() && l.back() == ' ') l.pop_back();
                lines.push_back(l);
                if (bar == std::string::npos) break;
                start = bar + 1;
            }
            say(*c, e, lines);
            out += std::format("#{} speaks {} line{}\n", e, lines.size(), lines.size() == 1 ? "" : "s");
        });
    dangine::console().addCommand("speak_next", "speak_next [who]: finish the line being typed, or go to the next (like E)",
                                  [c](const Console::Args& a, std::string& out) {
                                      Entity e = a.size() > 1 ? findSpeaker(*c, a[1]) : dangine::kNoEntity;
                                      if (a.size() < 2) { // the nearest speaker
                                          c->scene.registry.each<Speech>([&](Entity s, Speech&) {
                                              if (e == dangine::kNoEntity || s != c->scene.playerEntity) e = s;
                                          });
                                      }
                                      out += advanceSpeech(*c, e) ? "ok\n" : "not speaking\n";
                                  });
}
