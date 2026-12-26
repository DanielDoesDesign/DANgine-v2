#include "agents/input/player_intent.h"

#include "agents/movement/move_actions.h"

#include <dangine/bindings.h>
#include <dangine/cvar.h>
#include <dangine/input.h>

#include <optional>
#include <string>

namespace squadfare {

using namespace dangine;

namespace {
// The key a cvar names, parsed again only when the cvar's text changes.
struct KeyCvar {
    const char* name;
    std::string text;
    std::optional<Key> key;
    std::optional<Key> get() {
        const CVar* v = cvars().find(name);
        if (!v) return std::nullopt;
        if (v->value != text) {
            text = v->value;
            key = keyFromName(text);
        }
        return key;
    }
};
KeyCvar dodgeKey{"sf_key_dodge", {}, {}};
KeyCvar meleeKey{"sf_key_melee", {}, {}};
KeyCvar jetKey{"sf_key_jet", {}, {}};
} // namespace

void registerPlayerKeys() {
    CVarRegistry& cv = cvars();
    cv.add("sf_key_dodge", "Space", "Squadfare's dodge key (a key name, as the bind_ cvars)");
    cv.add("sf_key_melee", "F", "Squadfare's melee key: the lunge (a key name, as the bind_ cvars)");
    cv.add("sf_key_jet", "Mouse 2", "Squadfare's jetpack key, held (a key name, as the bind_ cvars)");
}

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
