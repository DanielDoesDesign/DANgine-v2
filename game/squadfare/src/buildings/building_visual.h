#pragma once
// A building's look by its health (gameplay/buildings/BuildingVisualSystem, building_data.gd): a
// model per damage state, swapped as the health falls: normal above half, half damaged at or below
// 50 %, quarter damaged at or below 25 %, destroyed at 0 (no destroyed model: hidden). The models
// are .obj or MagicaVoxel .vox files (assets/data/buildings.csv); a building without one stays the
// team-tinted blockout box.
#include <dangine/scene.h>

#include <array>
#include <string>

namespace squadfare {

enum class BuildingState { Normal, HalfDamaged, QuarterDamaged, Destroyed };

struct BuildingVisual {
    std::array<std::string, 4> models; // by BuildingState
    int shown = -1;                    // the state on screen (-1: none yet)
};

// The state for a health fraction (_on_health_changed).
BuildingState buildingState(int health, int max);
// Each tick: swaps the model where the state changed.
void buildingVisualSystem(dangine::Scene& scene);

} // namespace squadfare
