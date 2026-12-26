#pragma once
// The player's movement on the console and the watches (docs/squadfare/movement.md):
// commands sf_knockback, sf_mass, sf_stamina, sf_move_reload; watches sf_x, sf_y, sf_z, sf_speed,
// sf_vy, sf_ground, sf_knockback, sf_mass, sf_state, sf_dodge_cd, sf_facing, sf_stamina, sf_fuel,
// sf_jetting.
#include <dangine/scene.h>

namespace squadfare {

void registerMovementDebug(dangine::Scene& scene);

} // namespace squadfare
