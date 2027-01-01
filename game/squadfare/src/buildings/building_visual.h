#pragma once
// A building's look by its health (gameplay/buildings/BuildingVisualSystem, building_data.gd): a
// model per damage state, swapped as the health falls: normal above half, half damaged at or below
// 50 %, quarter damaged at or below 25 %, destroyed at 0 (no destroyed model: hidden). The models
// are .obj or MagicaVoxel .vox files (named in the kind's prefab file); a building without one stays the
// team-tinted blockout box.
//
// Loading: a building is spawned with its normal model only (it is part of the level). Its damaged
// states load afterwards, quietly: sf_building_preload_delay seconds after it spawned (5), then one
// model at a time across every building, sf_building_preload_gap seconds apart (0.5). Each is read
// and decoded on a worker thread (AssetCache::modelAsync); only its GPU upload runs on the main
// thread, inside the frame's commit budget. A hit before then loads the state it needs at once (the old way).
#include <dangine/scene.h>

#include <array>
#include <string>

namespace squadfare {

enum class BuildingState { Normal, HalfDamaged, QuarterDamaged, Destroyed };

struct BuildingVisual {
    std::array<std::string, 4> models; // by BuildingState
    int shown = -1;                    // the state on screen (-1: none yet)
    float preloadIn = 5.0f;            // seconds until its damaged states start loading (set when it is made)
    int preloaded = 1;                 // states loaded so far, in order (the normal one with the level)
};

// The delay a new building waits before its damaged states load (sf_building_preload_delay).
float buildingPreloadDelay();
// Each tick: counts the buildings' delays down and loads the next waiting damaged state, at most
// one per sf_building_preload_gap seconds over all buildings. Watch sf_building_states_waiting.
void buildingPreloadSystem(dangine::Scene& scene, float dt);

// The state for a health fraction (_on_health_changed).
BuildingState buildingState(int health, int max);
// Each tick: swaps the model where the state changed.
void buildingVisualSystem(dangine::Scene& scene);

} // namespace squadfare
