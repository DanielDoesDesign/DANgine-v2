#pragma once
// The console commands that drive a scene, for any game on the engine:
//   level, respawn, spawn, flag, area_stream: levels, prefabs and world flags
//   cutscene, errand, quests, say: the story systems
//   noclip, look, cam_look, wireframe: the player and the view
//   rig_spawn, rig_play (and the rig_* watches): animated models
//   doc_commands: COMMANDS.md, the engine's half then the game's (`gameDocIntro` opens the game's half)
// The game's part comes through the scene's hooks: takeControl (level, cutscene), lookText (look),
// levelHooks.respawn and levelHooks.entered.
#include <functional>
#include <string_view>

namespace dangine {

struct Scene;
// Where commands, tools and watches registered once find the scene each time (null: none runs).
using SceneSource = std::function<Scene*()>;

// The commands on whatever scene `source` gives each time ("no scene is running" without one).
void registerSceneCommands(SceneSource source, std::string_view gameDocIntro);
// The same on one scene for the whole run (an app that owns its scene).
void registerSceneCommands(Scene& scene, std::string_view gameDocIntro);
// The tweaks' commands and watches (tweaks.h; tweak_commands.cpp), part of registerSceneCommands.
void tweakCommands(const SceneSource& src);

} // namespace dangine
