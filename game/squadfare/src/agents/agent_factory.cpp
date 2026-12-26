#include "agents/agent_factory.h"

#include "agents/movement/jetpack.h"
#include "agents/movement/mover.h"
#include "agents/stats/stamina.h"

#include <dangine/player.h>

namespace squadfare {

using namespace dangine;

Agent wirePlayer(Scene& scene, const MoveRules& rules, const std::string& visual) {
    const Agent player = makeAgent(scene, scene.playerEntity, {.controller = "squadfare_player", .movement = "squadfare"});
    possess(scene, player);
    const Jetpack jet;
    if (scene.player) { // the capsule, mass and speeds on its body (the Player drives it now)
        PlayerMoveSettings& s = scene.player->playerBody().settings();
        applyMoveRules(rules, s);
        s.terminalUp = jet.terminalUp;
    }
    scene.registry.add<Mover>(scene.playerEntity, {rules});
    scene.registry.add<Stamina>(scene.playerEntity, staminaFrom(rules));
    scene.registry.add<Jetpack>(scene.playerEntity, jet);
    scene.registry.add<Visual>(scene.playerEntity, {visual});
    return player;
}

} // namespace squadfare
