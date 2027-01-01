#pragma once
// The studio's Entity tab (docs/editor/editor.md): any prefab built on a bench (bench.h), with every
// component it carries listed and edited by the Level tab's inspector (bench_inspector.h). The same for a cube,
// a turret, a zombie or a gun: the tab only knows "create this name" in the bench's own scene, never
// the running level's.
//
// The engine puts its primitives on the bench's prefab list; the game adds its own recipes:
//
//   setBenchPrefabs({.add = [](Scene& bench) { registerProps(bench); ... },
//                    .update = [](Scene& bench, float dt, const Camera& camera) { agentVisualSystem(bench, dt, camera); },
//                    .files = [](std::string_view kind) { return std::vector<PrefabFile>{{"CSV", "game/mine/assets/data/props.csv", "crate,"}}; }});
//   setComponentHelp("Spawner", "Makes waves of mobs every few seconds.");
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
struct Camera;

// A source file a prefab is made from: a row of its tooltip, and "Open <what>" in its right-click menu.
struct PrefabFile {
    std::string what; // "JSON", "CSV", "Recipe"
    std::string path; // from the repository's root: "game/squadfare/assets/data/props.csv"
    std::string at;   // how the line to open starts ("turret,", "EntityId spawnMob("); "": the top
    std::string note; // what it gives the prefab, for the tooltip; may be ""
};

struct BenchPrefabs {
    // Adds the game's recipes to the bench scene's `prefabs` (once per bench scene). It must touch only that
    // scene: no console commands, watches or event subscribers, which would then point at the bench.
    std::function<void(Scene& bench)> add;
    // Each render: what draws the look (sprites dressed, animated). No gameplay. May be null.
    std::function<void(Scene& bench, float dt, const Camera& camera)> update;
    // The files a kind is made from. May be null, or return none for a kind that is not the game's.
    std::function<std::vector<PrefabFile>(std::string_view kind)> files;
    // Why a kind's edits cannot be kept for all of it ("": they can): the game never applies its tweaks. May be null.
    std::function<std::string(std::string_view kind)> noKeep;
};
void setBenchPrefabs(BenchPrefabs prefabs);

// What a component does, in a plain sentence, for its tooltip; by its short name ("Health"). The engine
// describes its own and its modules'.
void setComponentHelp(const std::string& component, std::string text);

// The tab, and its console command ed_entity. Once.
void registerEntityTab();

} // namespace dangine
