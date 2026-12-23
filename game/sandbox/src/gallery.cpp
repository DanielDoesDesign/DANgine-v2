#include "gallery.h"

#include "hud.h"
#include "player.h"
#include "prefabs.h"
#include "systems.h"
#include "town.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <set>

using dangine::Entity;
using nlohmann::json;

json buildGallery(const json& level) {
    json out = level;
    const json& g = level.at("gallery");
    const int cols = g.value("columns", 6);
    const int cell = g.value("cell", 3);       // tiles per exhibit
    const int bigCell = g.value("bigCell", 6); // tiles per large model
    const std::set<std::string> big = g.value("big", std::set<std::string>{});
    const std::set<std::string> skip = g.value("skip", std::set<std::string>{});
    const float s = level.value("tileSize", 2.0f);

    std::vector<std::string> small, large;
    for (std::string_view name : prefabNames()) {
        const std::string n(name);
        if (skip.contains(n)) continue;
        (big.contains(n) ? large : small).push_back(n);
    }
    const int smallRows = (static_cast<int>(small.size()) + cols - 1) / cols;
    const int bigCols = std::max(1, cols * cell / bigCell);
    const int bigRows = (static_cast<int>(large.size()) + bigCols - 1) / bigCols;
    const int width = cols * cell + 2;
    const int lobby = 3; // open rows at the bottom where you arrive
    const int height = 1 + smallRows * cell + bigRows * bigCell + lobby + 1;

    std::vector<std::string> grid(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '.'));
    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            if (r == 0 || c == 0 || r == height - 1 || c == width - 1) grid[r][c] = '#';
        }
    }
    // Pillars at inner cell corners: walls inside the hall show the texture squares too.
    for (int r = 1 + cell; r < 1 + smallRows * cell; r += cell) {
        for (int c = 1 + cell; c < width - 1; c += cell) grid[r][c] = '#';
    }
    grid[height - 2][width / 2] = 'S';
    out["grid"] = grid;

    json exhibits = json::array(), entities = json::array();
    const auto centre = [&](int c0, int r0, int span) { return json::array({(c0 + span * 0.5f) * s, (r0 + span * 0.5f) * s}); };
    for (std::size_t i = 0; i < small.size(); ++i) {
        const int c = static_cast<int>(i) % cols, r = static_cast<int>(i) / cols;
        exhibits.push_back({{"type", small[i]}, {"pos", centre(1 + c * cell, 1 + r * cell, cell)}});
    }
    const int bigTop = 1 + smallRows * cell;
    for (std::size_t i = 0; i < large.size(); ++i) {
        const int c = static_cast<int>(i) % bigCols, r = static_cast<int>(i) / bigCols;
        exhibits.push_back({{"type", large[i]}, {"pos", centre(1 + c * bigCell, bigTop + r * bigCell, bigCell)}});
    }
    // A few torches along the side walls (the ambient does most of the lighting).
    for (int r = 4; r < height - 2; r += 8) {
        entities.push_back({{"type", "torch"}, {"pos", {s + 0.4f, (r + 0.5f) * s}}});
        entities.push_back({{"type", "torch"}, {"pos", {(width - 1) * s - 0.4f, (r + 0.5f) * s}}});
    }
    out["entities"] = entities;
    out["_exhibits"] = exhibits;
    return out;
}

void finishGallery(GameContext& ctx, const json& level) {
    for (const json& x : level.value("_exhibits", json::array())) {
        const std::string type = x["type"];
        const glm::vec3 p(x["pos"][0].get<float>(), 0.0f, x["pos"][1].get<float>());
        const Entity e = spawnPrefab(ctx, type, p, 180.0f); // facing the lobby
        if (e == dangine::kNoEntity) continue;
        // Still life: no chasing, no biting, no doors to fall through, nothing to pocket.
        ctx.registry.remove<Brain>(e);
        ctx.registry.remove<Attacker>(e);
        ctx.registry.remove<Portal>(e);
        ctx.registry.remove<Pickup>(e);
        ctx.registry.add<Exhibit>(e, {type});
    }
    ctx.spawns.erase("_door");
    lightingSystem(ctx); // light the exhibits that arrived after the level's lighting pass
}

Entity exhibitInView(GameContext& ctx) {
    const dangine::Camera& cam = ctx.player->camera();
    const glm::vec2 eye(cam.position.x, cam.position.z);
    const glm::vec2 fwd = glm::normalize(glm::vec2(cam.forward().x, cam.forward().z));
    Entity best = dangine::kNoEntity;
    float bestAlong = 14.0f; // the nearest exhibit under the crosshair
    ctx.registry.each<Exhibit, Transform>([&](Entity e, Exhibit&, Transform& t) {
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
    const Entity e = ctx.registry.count<Exhibit>() ? exhibitInView(ctx) : dangine::kNoEntity;
    const Entity focus = interactFocus(ctx);
    const Interactable* it = focus ? ctx.registry.get<Interactable>(focus) : nullptr;
    if (!e) return it ? "E: " + it->prompt : "";
    const std::string label = std::format("[{}]", ctx.registry.get<Exhibit>(e)->label);
    return focus == e && it ? std::format("{}  E: {}", label, it->prompt) : label; // the use prompt only if it is this one's
}

void gallerySystem(GameContext& ctx) {
    if (ctx.registry.count<Exhibit>() == 0 || ctx.openShop) return;
    if (exhibitInView(ctx)) ctx.hud->setPrompt(lookText(ctx));
}
