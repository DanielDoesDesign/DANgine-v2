#include "levels/level_format.h"

#include "levels/level_catalog.h"

#include <dangine/levels.h>
#include <dangine/tiles/tile_map.h>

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
    files.kind = [](const nlohmann::json&) { return std::string("level"); };
    files.size = [](const nlohmann::json& level) {
        const std::string tiles = level.value("tiles", std::string());
        if (tiles.empty()) return std::string("flat");
        int w = 0, h = 0;
        return dangine::tiles::tileSidecarSize("assets/" + tiles, w, h) ? std::format("{} x {} tiles", w, h) : std::string("?");
    };
    // A flat floor (no "tiles": the tile kind sizes it to its entities) with one player start.
    files.create = [](const std::string& name, const nlohmann::ordered_json& meta) {
        nlohmann::ordered_json doc = {{"name", name}};
        for (const auto& [key, value] : meta.items()) doc[key] = value;
        doc["entities"] = nlohmann::ordered_json::array(
            {{{"type", "player_start"}, {"pos", {8.0, 0.0, 8.0}}, {"yaw", 0.0}, {"name", "SpawnPoint"}, {"groups", {"spawn_any", "spawn_freeroam"}}}});
        return doc;
    };
    dangine::setLevelFiles(std::move(files));
}

} // namespace squadfare
