#include "agents/input/player_intent.h"

#include "agents/input/key_cvar.h"
#include "agents/movement/move_actions.h"

#include <dangine/bindings.h>
#include <dangine/cvar.h>
#include <dangine/input.h>

#include <optional>
#include <string>

namespace squadfare {

using namespace dangine;

namespace {
KeyCvar dodgeKey{"sf_key_dodge"};
KeyCvar meleeKey{"sf_key_melee"};
KeyCvar jetKey{"sf_key_jet"};
} // namespace

PlayerInput playerIntent(const Input& in, float yaw) {
    PlayerInput pin; // fresh each tick: what the keys say now
    const auto key = [&](Act a) { return held(in, a) ? 1.0f : 0.0f; };
    pin.move = {key(Act::Right) - key(Act::Left), key(Act::Forward) - key(Act::Back)};
    pin.yaw = yaw;
    pin.run = held(in, Act::Run);
    const MoveActions& act = moveActions();
    if (const auto k = dodgeKey.get()) pin.setAction(act.dodge, in.down(*k), in.pressed(*k));
    if (const auto k = meleeKey.get()) pin.setAction(act.melee, in.down(*k), in.pressed(*k));
    if (const auto k = jetKey.get()) pin.setAction(act.jet, in.down(*k), in.pressed(*k));
    return pin;
}

} // namespace squadfare
