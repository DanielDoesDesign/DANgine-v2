#pragma once
// What agents look like (subsystems/visual: SpriteManager.gd, agent_shadow.gd): every agent with a
// Visual gets its character's 8-direction sheet (dangine_sprites8) and a blob shadow; the sheet
// swaps when the Visual id changes (the editor's dropdown, sf_visual_set). Facing follows the
// body's motion; the action follows the movement state (jump in the air, dash, attack, walk, run).
#include "agents/movement/mover.h"

#include <dangine/camera.h>
#include <dangine/scene.h>

#include <string>

namespace squadfare {

// The sheet action for a movement state (dash for the dodge, attack for the lunge, jump in the air).
const char* actionFor(MoveState state, bool onGround);

// The Visual id whose sheet an agent shows now.
struct ShownVisual {
    std::string id;
};

// Sheets, facing and actions for every agent with a Visual, then the sprite animation and hit flash.
// A two-layer character (torso.h) faces its aim and walks its legs by its movement state.
void agentVisualSystem(dangine::Scene& scene, float dt, const dangine::Camera& camera);

} // namespace squadfare
