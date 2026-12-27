#pragma once
// A death (common/death.gd): the body is removed, unless it respawns (the player and the AI agents:
// agents/respawn/respawn.h).
namespace squadfare {

// Subscribes to the combat module's deaths. Register after anything that reads the body (death_drop).
void registerDeath();

} // namespace squadfare
