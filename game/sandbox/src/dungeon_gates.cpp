#include "dungeon_gates.h"
#include <dangine/levels.h>

#include "hud.h"
#include "prefabs.h"

#include <dangine/log.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <fstream>
#include <random>

using dangine::EntityId;
using nlohmann::json;

namespace {

constexpr float kPressDepth = 0.03f, kPressTime = 0.18f;
constexpr std::array<const char*, 3> kSizes{"small", "normal", "large"};
constexpr std::array<const char*, 3> kMonsters{"few", "normal", "many"};
constexpr std::array<const char*, 5> kRoman{"I", "II", "III", "IV", "V"};
// Danger lamp colours, I (green) to V (red); above 1 so the lamp glows.
constexpr std::array<glm::vec3, 5> kDangerColour{glm::vec3(0.5f, 1.9f, 0.6f), glm::vec3(1.2f, 1.9f, 0.5f),
                                                 glm::vec3(1.9f, 1.7f, 0.4f), glm::vec3(2.0f, 1.0f, 0.3f),
                                                 glm::vec3(2.1f, 0.4f, 0.3f)};

json readLevel(const std::string& level) {
    std::ifstream in("assets/maps/" + dangine::levelFileName(level));
    if (!in) return json::object();
    try {
        return json::parse(in);
    } catch (const json::exception& e) {
        dangine::log::error("sandbox: gate level '{}': {}", level, e.what());
        return json::object();
    }
}

std::string settingText(const DungeonGate& g, int setting) {
    switch (setting) {
    case 0: return std::format("Danger: {}", kRoman[static_cast<std::size_t>(g.danger - 1)]);
    case 1: return std::format("Size: {}", kSizes[static_cast<std::size_t>(g.size)]);
    case 2: return std::format("Monsters: {}", kMonsters[static_cast<std::size_t>(g.monsters)]);
    default: return g.fresh ? "Layout: new every time" : "Layout: the usual";
    }
}

// Prompts and the lamp follow the gate's settings.
void refresh(GameContext& ctx, EntityId gate) {
    const DungeonGate* g = ctx.scene.registry.get<DungeonGate>(gate);
    if (!g) return;
    if (dangine::Interactable* it = ctx.scene.registry.get<dangine::Interactable>(gate)) {
        it->prompt = g->generated
                         ? std::format("Enter {} (danger {}, {}, {} monsters{})", g->title,
                                       kRoman[static_cast<std::size_t>(g->danger - 1)], kSizes[static_cast<std::size_t>(g->size)],
                                       kMonsters[static_cast<std::size_t>(g->monsters)], g->fresh ? ", new layout" : "")
                         : std::format("Enter {} (danger {})", g->title, kRoman[static_cast<std::size_t>(g->danger - 1)]);
    }
    ctx.scene.registry.each<GateControl, dangine::Interactable>([&](EntityId, GateControl& c, dangine::Interactable& it) {
        if (c.gate == gate) it.prompt = settingText(*g, c.setting) + " - change";
    });
    ctx.scene.registry.each<GateLamp, dangine::ModelVisual>([&](EntityId, GateLamp& l, dangine::ModelVisual& m) {
        if (l.gate == gate) m.tint = kDangerColour[static_cast<std::size_t>(g->danger - 1)];
    });
}

EntityId spawnModel(GameContext& ctx, const char* model, const glm::vec3& at) {
    const EntityId e = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Name>(e, {model});
    ctx.scene.registry.add<dangine::Transform>(e, {at, 180.0f}); // front (+z) toward -z: out of a south wall
    ctx.scene.registry.add<dangine::ModelVisual>(e, {ctx.scene.assets.model(*ctx.scene.renderer, blockbenchModelPath(model))});
    return e;
}

// The settings as a merge patch over the level file. The exit door keeps its door shut: the way back
// to the gallery (elsewhere exit doors stand open, ready to be linked portals).
json runPatch(const DungeonGate& g) {
    json patch = {{"_for", g.level}, {"danger", g.danger}, {"door", true}, {"exit", {{"level", "gallery"}, {"spawn", "gate_" + g.level}}}};
    if (!g.generated) return patch; // hand-made: only the danger changes
    constexpr float kScale[] = {0.75f, 1.0f, 1.3f}, kCount[] = {0.5f, 1.0f, 1.7f};
    const float s = kScale[g.size];
    json gen = {{"width", std::max(20, static_cast<int>(std::lround(g.width * s)))},
                {"height", std::max(16, static_cast<int>(std::lround(g.height * s)))},
                {"rooms", std::max(3, g.rooms + (g.size == 0 ? -2 : g.size == 2 ? 3 : 0))}};
    if (g.fresh) gen["seed"] = std::random_device{}() % 100000u + 1u;
    patch["generate"] = gen;
    patch["populate"] = {{"count", std::max(1, static_cast<int>(std::lround(g.count * kCount[g.monsters])))}};
    return patch;
}

} // namespace

void spawnDungeonGate(GameContext& ctx, const std::string& level, float x, float wallZ) {
    const json j = readLevel(level);
    const json gen = j.value("generate", json::object()), pop = j.value("populate", json::object());
    DungeonGate g{.level = level, .title = j.value("name", level), .danger = std::clamp(j.value("danger", 1), 1, 5)};
    g.baseDanger = g.danger;
    g.generated = j.contains("generate");
    if (g.generated) g.title += " [generated]"; // a seeded layout, unlike the hand-made dungeons
    g.width = gen.value("width", 36);
    g.height = gen.value("height", 28);
    g.rooms = gen.value("rooms", 8);
    g.count = pop.value("count", 6);

    const EntityId gate = spawnModel(ctx, "dungeon_gate", {x, 0.0f, wallZ});
    if (const dangine::ModelVisual* m = ctx.scene.registry.get<dangine::ModelVisual>(gate); m && m->model) addModelCollidersTo(ctx, gate, *m->model);
    ctx.scene.registry.add<DungeonGate>(gate, g);
    ctx.scene.registry.add<dangine::Interactable>(gate, {"", "gate_enter", 3.2f});
    for (float side : {-1.19f, 1.19f}) { // the sconces' flames
        const EntityId light = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Transform>(light, {{x + side, 0.0f, wallZ - 0.69f}});
        ctx.scene.registry.add<dangine::LightSource>(light, {.color = {1.15f, 0.7f, 0.35f}, .radius = 5.0f, .height = 2.05f});
    }
    // The panel to the gate's right (as you face it), its buttons and the danger lamp. A hand-made
    // level has only the danger button; a generated one also size, monsters and layout.
    const float px = x - 2.35f;
    spawnModel(ctx, "gate_panel", {px, 0.0f, wallZ});
    constexpr float kButtonX[] = {-4.5f, -1.5f, 1.5f, 4.5f};
    for (int i = 0; i < (g.generated ? 4 : 1); ++i) {
        const glm::vec3 at(px - kButtonX[i] / 16.0f, 20.0f / 16.0f, wallZ - 3.0f / 16.0f);
        const EntityId b = spawnModel(ctx, "gate_button", at);
        ctx.scene.registry.add<GateControl>(b, {gate, i, 0.0f, at});
        ctx.scene.registry.add<dangine::Interactable>(b, {"", "gate_set", 2.4f, 0.085f});
    }
    const EntityId lamp = spawnModel(ctx, "gate_lamp", {px, 33.0f / 16.0f, wallZ});
    ctx.scene.registry.add<GateLamp>(lamp, {gate});
    ctx.scene.world.spawns["gate_" + level] = {{x, 0.0f, wallZ - 3.0f}, 180.0f}; // facing the gate
    refresh(ctx, gate);
}

std::string useGate(GameContext& ctx, EntityId focus) {
    if (GateControl* c = ctx.scene.registry.get<GateControl>(focus)) {
        DungeonGate* g = ctx.scene.registry.get<DungeonGate>(c->gate);
        if (!g) return "nothing happens";
        switch (c->setting) {
        case 0: g->danger = g->danger % 5 + 1; break;
        case 1: g->size = (g->size + 1) % 3; break;
        case 2: g->monsters = (g->monsters + 1) % 3; break;
        default: g->fresh = !g->fresh; break;
        }
        c->pressed = kPressTime;
        refresh(ctx, c->gate);
        const std::string text = settingText(*g, c->setting);
        ctx.hud->message(std::format("*click* {}", text));
        return text;
    }
    if (const DungeonGate* g = ctx.scene.registry.get<DungeonGate>(focus)) {
        ctx.scene.levelPatch = runPatch(*g).dump();
        ctx.scene.travel = dangine::Travel{g->level, "start", std::format("You pass through the gate into {}...", g->title)};
        return "entering " + g->level;
    }
    return "nothing happens";
}

void gateSystem(GameContext& ctx, float dt) {
    ctx.scene.registry.each<GateControl, dangine::Transform>([&](EntityId, GateControl& c, dangine::Transform& t) {
        if (c.pressed <= 0.0f) return;
        c.pressed = std::max(0.0f, c.pressed - dt);
        const float k = std::sin(c.pressed / kPressTime * 3.14159265f);
        t.position = c.rest + glm::vec3(0.0f, 0.0f, kPressDepth * k); // into the panel (the wall is +z)
    });
}
