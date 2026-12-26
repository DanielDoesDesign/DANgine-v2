#include "gallery.h"

#include <dangine/core_systems.h>

#include "dungeon_gates.h"

#include "hud.h"
#include <dangine/player.h>
#include "prefabs.h"
#include "systems.h"
#include "town.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <map>
#include <set>

using dangine::EntityId;
using nlohmann::json;

namespace {

// How many tiles a prop needs, square, centred on its origin (with a little air round it).
int tileSpan(GameContext& ctx, std::string_view prefab, float tileSize) {
    const dangine::ModelAsset* m = ctx.scene.assets.model(*ctx.scene.renderer, blockbenchModelPath(prefab));
    if (!m) return 1;
    const glm::vec3 lo = m->obj.boundsMin, hi = m->obj.boundsMax;
    const float half = std::max({-lo.x, hi.x, -lo.z, hi.z});
    return std::clamp(static_cast<int>(std::ceil((2.0f * half + 0.2f) / tileSize)), 1, 3);
}

} // namespace

json buildGallery(const json& level, GameContext& ctx) {
    json out = level;
    const json& g = level.at("gallery");
    const int cols = g.value("columns", 6);
    const int cell = g.value("cell", 3);       // tiles per exhibit
    const int bigCell = g.value("bigCell", 6); // tiles per large model
    const std::set<std::string> big = g.value("big", std::set<std::string>{});
    std::set<std::string> skip = g.value("skip", std::set<std::string>{});
    const float s = level.value("tileSize", 2.0f);
    const int width = cols * cell + 2;

    // The model hall (north, through a door): every Blockbench prop in a tight grid, rows of
    // equal-span props with an aisle in front of each row; fronts (+z) face the aisle.
    struct Placed { std::string type; int c, r, span; };
    std::vector<Placed> props;
    int hallRows = 0;
    if (g.contains("modelHall")) {
        const json& mh = g["modelHall"];
        const std::set<std::string> mhSkip = mh.value("skip", std::set<std::string>{});
        const int margin = mh.value("margin", 1); // free tiles along the side walls
        std::map<int, std::vector<std::string>> bySpan;
        for (std::string_view name : blockbenchPrefabs()) {
            skip.insert(std::string(name)); // shown here, not in the main hall
            if (!mhSkip.contains(std::string(name))) bySpan[tileSpan(ctx, name, s)].push_back(std::string(name));
        }
        const int usable = width - 2 - 2 * margin;
        int r = 2; // a walkway along the north wall
        for (auto& [span, names] : bySpan) {
            std::sort(names.begin(), names.end());
            int c = 0;
            for (const std::string& n : names) {
                if (c + span > usable) c = 0, r += span + 1;
                props.push_back({n, 1 + margin + c, r, span});
                c += span;
            }
            r += span + 1; // the row, then its aisle
        }
        hallRows = r; // rows 1..r-1 are the hall; row r is the wall with the door
    }
    const int top = hallRows; // the main hall's north wall

    std::vector<std::string> small, large;
    for (std::string_view name : prefabNames()) {
        const std::string n(name);
        if (skip.contains(n)) continue;
        (big.contains(n) ? large : small).push_back(n);
    }
    const int smallRows = (static_cast<int>(small.size()) + cols - 1) / cols;
    const int bigCols = std::max(1, cols * cell / bigCell);
    const int bigRows = (static_cast<int>(large.size()) + bigCols - 1) / bigCols;
    const int lobby = 3; // open rows at the bottom where you arrive
    const int mainBottom = top + 1 + smallRows * cell + bigRows * bigCell + lobby; // its south wall
    // The dungeon hall (south, through a door): a gate per dungeon along its far wall.
    const std::vector<std::string> dungeons = g.value("dungeons", std::vector<std::string>{});
    const int gateRows = dungeons.empty() ? 0 : g.value("gateHall", 7);
    const int height = mainBottom + 1 + gateRows;

    std::vector<std::string> grid(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '.'));
    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            if (r == 0 || c == 0 || r == height - 1 || c == width - 1 || (top > 0 && r == top) ||
                (gateRows > 0 && r == mainBottom)) {
                grid[r][c] = '#';
            }
        }
    }
    if (top > 0) grid[top][width / 2 - 1] = grid[top][width / 2] = '.'; // the door between the halls
    if (gateRows > 0) grid[mainBottom][width / 2 - 2] = grid[mainBottom][width / 2 + 1] = '.'; // either side of the start
    // Pillars at inner cell corners: walls inside the hall show the texture squares too.
    for (int r = top + 1 + cell; r < top + 1 + smallRows * cell; r += cell) {
        for (int c = 1 + cell; c < width - 1; c += cell) grid[r][c] = '#';
    }
    out["grid"] = grid;

    json exhibits = json::array(), entities = json::array();
    const auto centre = [&](int c0, int r0, int span) { return json::array({(c0 + span * 0.5f) * s, (r0 + span * 0.5f) * s}); };
    for (std::size_t i = 0; i < small.size(); ++i) {
        const int c = static_cast<int>(i) % cols, r = static_cast<int>(i) / cols;
        exhibits.push_back({{"type", small[i]}, {"pos", centre(1 + c * cell, top + 1 + r * cell, cell)}});
    }
    const int bigTop = top + 1 + smallRows * cell;
    for (std::size_t i = 0; i < large.size(); ++i) {
        const int c = static_cast<int>(i) % bigCols, r = static_cast<int>(i) / bigCols;
        exhibits.push_back({{"type", large[i]}, {"pos", centre(1 + c * bigCell, bigTop + r * bigCell, bigCell)}});
    }
    for (const Placed& p : props) exhibits.push_back({{"type", p.type}, {"pos", centre(p.c, p.r, p.span)}, {"yaw", 0.0f}});
    // Torches: along both side walls every few tiles, along the north wall, and beside every
    // other pillar of the main hall, so the light pools and the haze glows between them.
    const auto torch = [&](float x, float z) { entities.push_back({{"type", "torch"}, {"pos", {x, z}}}); };
    for (int r = 2; r < height - 1; r += 4) {
        if (r == top || r == mainBottom) continue;
        torch(s + 0.4f, (r + 0.5f) * s);
        torch((width - 1) * s - 0.4f, (r + 0.5f) * s);
    }
    for (int c = 3; c < width - 2; c += 5) torch((c + 0.5f) * s, s + 0.4f);
    if (gateRows > 0) {
        for (int c = 3; c < width - 2; c += 5) torch((c + 0.5f) * s, mainBottom * s - 0.4f); // the lobby's south wall
    }
    for (int r = top + 1 + cell, k = 0; r < top + 1 + smallRows * cell; r += cell) {
        for (int c = 1 + cell; c < width - 1; c += cell) {
            if (k++ % 2 == 0) torch((c + 0.5f) * s, (r + 1.0f) * s + 0.3f); // just south of the pillar
        }
    }
    // The gates, spread along the dungeon hall's south wall.
    json gates = json::array();
    for (std::size_t i = 0; i < dungeons.size(); ++i) {
        const float x = (1.0f + (static_cast<float>(i) + 0.5f) * static_cast<float>(width - 2) / static_cast<float>(dungeons.size())) * s;
        gates.push_back({{"level", dungeons[i]}, {"x", x + 0.65f}, {"wallZ", (height - 1) * s}});
    }
    out["_gates"] = gates;
    if (gateRows > 0) out["_spawns"]["dungeons"] = {{"pos", {(width / 2) * s, (mainBottom + 2.5f) * s}}, {"yaw", 180.0f}};
    entities.push_back({{"type", "player_start"}, {"pos", {(width / 2 + 0.5f) * s, (mainBottom - 0.5f) * s}}, {"yaw", 180.0}}); // facing north, into the hall
    out["entities"] = entities;
    out["_exhibits"] = exhibits;
    if (top > 0) out["_spawns"]["models"] = {{"pos", {(width / 2) * s, (top - 0.5f) * s}}, {"yaw", 0.0f}}; // inside the door, looking in
    return out;
}

void finishGallery(GameContext& ctx, const json& level) {
    for (const json& x : level.value("_exhibits", json::array())) {
        const std::string type = x["type"];
        const glm::vec3 p(x["pos"][0].get<float>(), 0.0f, x["pos"][1].get<float>());
        const EntityId e = spawnPrefab(ctx, type, p, x.value("yaw", 180.0f)); // main hall: facing the lobby
        if (e == dangine::kNoEntity) continue;
        // Still life: no chasing, no biting, no doors to fall through, nothing to pocket.
        ctx.scene.registry.remove<Brain>(e);
        ctx.scene.registry.remove<Attacker>(e);
        ctx.scene.registry.remove<dangine::Portal>(e);
        ctx.scene.registry.remove<Pickup>(e);
        ctx.scene.registry.add<Exhibit>(e, {type});
    }
    const json& g = level.at("gallery");
    std::set<std::string> leftOut = g.value("skip", std::set<std::string>{});
    if (g.contains("modelHall")) leftOut.merge(g["modelHall"].value("skip", std::set<std::string>{}));
    ctx.galleryLeftOut = static_cast<int>(leftOut.size());
    ctx.scene.world.spawns.erase("_door");
    for (const json& gate : level.value("_gates", json::array())) {
        spawnDungeonGate(ctx, gate["level"], gate["x"].get<float>(), gate["wallZ"].get<float>());
    }
    const json spawns = level.value("_spawns", json::object()); // a local: items() must not outlive it
    for (const auto& [name, sp] : spawns.items()) {
        ctx.scene.world.spawns[name] = {{sp["pos"][0].get<float>(), 0.0f, sp["pos"][1].get<float>()}, sp.value("yaw", 0.0f)};
    }
    dangine::lightingSystem(ctx.scene); // light the exhibits that arrived after the level's lighting pass
}

EntityId exhibitInView(GameContext& ctx) {
    const dangine::Camera& cam = ctx.scene.player->camera();
    const glm::vec2 eye(cam.position.x, cam.position.z);
    const glm::vec2 fwd = glm::normalize(glm::vec2(cam.forward().x, cam.forward().z));
    EntityId best = dangine::kNoEntity;
    float bestAlong = 14.0f; // the nearest exhibit under the crosshair
    ctx.scene.registry.each<Exhibit, dangine::Transform>([&](EntityId e, Exhibit&, dangine::Transform& t) {
        const glm::vec2 to = glm::vec2(t.position.x, t.position.z) - eye;
        const float along = glm::dot(to, fwd);
        const float lateral = std::abs(to.x * fwd.y - to.y * fwd.x);
        if (along <= 0.3f || along >= bestAlong || lateral > 0.5f + along * 0.08f) return; // a narrow cone
        bestAlong = along;
        best = e;
    });
    return best;
}

std::string lookText(GameContext& ctx) {
    const EntityId e = ctx.scene.registry.count<Exhibit>() ? exhibitInView(ctx) : dangine::kNoEntity;
    const EntityId focus = interactFocus(ctx);
    const dangine::Interactable* it = focus ? ctx.scene.registry.get<dangine::Interactable>(focus) : nullptr;
    if (!e) return it ? "E: " + it->prompt : "";
    const std::string label = std::format("[{}]", ctx.scene.registry.get<Exhibit>(e)->label);
    return focus == e && it ? std::format("{}  E: {}", label, it->prompt) : label; // the use prompt only if it is this one's
}

void gallerySystem(GameContext& ctx) {
    if (ctx.scene.registry.count<Exhibit>() == 0 || ctx.openShop) return;
    if (exhibitInView(ctx)) ctx.hud->setPrompt(lookText(ctx));
}
