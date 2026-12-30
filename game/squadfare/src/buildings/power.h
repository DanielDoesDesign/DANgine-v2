#pragma once
// A team's power level (docs/design/ECONOMY.md; Command and Conquer's): every standing building of the
// team adds its buildings.csv `power`. Above 0 it produces (the generator), below 0 it uses (extractors,
// turrets, the station). A dead building counts nothing, so a generator that is down (a wreck,
// common/death.h) produces nothing until the repair gun brings it back. Low power: used above produced.
// The generator is a base's baseline power: war needs each side's Command and generator (match.cpp);
// when it goes down the stations stop. Power counts only in a match: in free play everything works.
#include <dangine/scene.h>

namespace squadfare {

struct PowerLevel {
    int produced = 0;
    int used = 0;
    bool low() const { return used > produced; }
};

// The team's level now, counted from its standing buildings.
PowerLevel teamPower(const dangine::Scene& scene, int team);

// Low power's effects (step 5): is `building` working? False for a building that uses power (power < 0)
// of a side (team 1 or 2) whose level was low at the last powerSystem tick: its menu actions but repair
// are refused, an extractor does not pay, a turret holds fire, the station does not open. True for
// anything else (the Command, the generator, team 0, not a building), and everything in free play.
bool powered(const dangine::Scene& scene, dangine::EntityId building);
// The fixed tick, before the buildings' systems: each side's level, kept for powered(). `active`: power
// counts (a match); false in free play.
void powerSystem(const dangine::Scene& scene, bool active);
// Does power count now (a match)? The HUD hides the level when not.
bool powerActive();

// Console sf_power; watches sf_power_produced, sf_power_used, sf_power_low (the player's team).
void registerPower(dangine::Scene& scene);

} // namespace squadfare
