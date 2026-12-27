#pragma once
// The engine's MCP tools for a running scene (see docs/DEVTOOLS.md): entity_list, player_state,
// player_goto, player_look, player_jump, player_stop, player_teleport, player_orbit,
// player_flythrough, player_noclip, probe, map_view. A game adds its own fields through the hooks
// and its own tools with dangine::addTool.
#include <dangine/player.h>
#include <dangine/scene.h>
#include <dangine/scene_commands.h>

#include <nlohmann/json.hpp>

#include <functional>

namespace dangine {

struct SceneToolHooks {
    std::function<void(const Scene&, EntityId, nlohmann::json&)> describe; // entity_list: the game's fields for one entity
    std::function<void(const Scene&, nlohmann::json&)> player;           // entity_list: the game's fields for the player
    std::function<void(const Scene&, EntityId, nlohmann::json&)> probed;   // probe: the game's fields for an entity hit
};

// Registers the tools once at start-up, on whatever scene `source` gives each time ("no scene is
// running" without one); `player` outlives them.
void registerSceneTools(Player& player, SceneSource source, SceneToolHooks hooks = {});
// The same on one scene for the whole run (an app that owns its scene).
void registerSceneTools(Player& player, Scene& scene, SceneToolHooks hooks = {});

} // namespace dangine
