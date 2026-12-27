#pragma once
// A death (common/death.gd): the body is removed. The player stays (no death flow yet: logged).
namespace squadfare {

// Subscribes to the combat module's deaths. Register after anything that reads the body (death_drop).
void registerDeath();

} // namespace squadfare
