#include "levels/level_format.h"

#include "levels/level_catalog.h"

#include <dangine/levels.h>
#include <dangine/tiles/tile_map.h>

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

#include <format>
#include <string>

namespace squadfare {

void registerLevelFormat() {
    dangine::LevelMetaField modes{.key = "modes", .label = "Modes", .kind = dangine::LevelMetaField::Kind::Choices,
                                  .help = "The game types the level select offers it for (LevelMeta.supported_game_types)."};
    for (const GameType& t : gameTypes()) modes.choices.emplace_back(t.mode, t.name);

    dangine::LevelFiles files;
    files.extension = ".SFlevel";
    files.onlyRegisteredKinds = true;
    files.meta.push_back(modes); // after the engine's title and description
    files.meta.push_back({.key = "size", .label = "World size", .kind = dangine::LevelMetaField::Kind::Size,
                          .help = "Width and depth in tiles: a flat floor to paint, written to maps/<name>.tiles on the first Save tiles.",
                          .initialSize = {100, 100}, .newOnly = true});
    files.kind = [](const nlohmann::json&) { return std::string("level"); };
    files.size = [](const nlohmann::json& level) {
        const std::string tiles = level.value("tiles", std::string());
        if (tiles.empty()) return std::string("flat");
        int w = 0, h = 0;
        if (dangine::tiles::tileSidecarSize("assets/" + tiles, w, h)) return std::format("{} x {} tiles", w, h);
        const nlohmann::json size = level.value("size", nlohmann::json()); // a new level, its tiles not saved yet
        if (size.is_array() && size.size() == 2) return std::format("{} x {} tiles (new)", size[0].dump(), size[1].dump());
        return std::string("?");
    };
    // A flat floor of the world size, its sidecar maps/<name>.tiles written on the first Save tiles
    // (the tile kind loads a missing sidecar of a sized level as flat), and a player start in the middle.
    files.create = [](const std::string& name, const nlohmann::ordered_json& meta) {
        nlohmann::ordered_json doc = {{"name", name}};
        for (const auto& [key, value] : meta.items()) doc[key] = value;
        if (!doc.contains("size")) doc["size"] = {100, 100};
        doc["tiles"] = "maps/" + name + ".tiles";
        const double x = doc["size"][0].get<int>() * 0.5, z = doc["size"][1].get<int>() * 0.5;
        doc["entities"] = nlohmann::ordered_json::array(
            {{{"type", "player_start"}, {"pos", {x, 0.0, z}}, {"yaw", 0.0}, {"name", "SpawnPoint"}, {"groups", {"spawn_any", "spawn_freeroam"}}}});
        return doc;
    };
    // A level's environment unless it has its own (environment.h): the light the tile meshes were baked
    // with before (ambient 0.6, sun 0.55); fog and sky off, their colours from the source's
    // CT/environment/world_environment.tscn (fog_light_color, the procedural sky's horizon).
    files.environment.light = {glm::vec3(0.6f), glm::vec3(0.55f), glm::normalize(glm::vec3(0.37f, 0.84f, 0.4f))};
    files.environment.fogColor = {0.614f, 0.757f, 0.847f};
    files.environment.skyHorizon = {0.662f, 0.672f, 0.687f};
    dangine::setLevelFiles(std::move(files));
}

} // namespace squadfare
