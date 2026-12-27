#pragma once
// What a hit does to the body it lands on (common/hurtbox.gd apply_hit): its knockback goes to the
// movement controller (the force over the mass, dying away by the weapon's damp): the player's body,
// or any other mover's Body. The damage itself is the combat module's (Health).
namespace squadfare {

void registerHurtboxKnockback();

} // namespace squadfare
