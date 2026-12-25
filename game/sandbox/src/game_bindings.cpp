#include "game_bindings.h"

namespace {
std::vector<dangine::Action> g_actions; // by Play
} // namespace

void registerGameBindings() {
    g_actions = dangine::registerBindings({
        {"bind_attack", "Attack", "Mouse 1"},
        {"bind_attack_alt", "Second attack", "Mouse 2"},
        {"bind_use", "Use / talk", "E"},
        {"bind_potion", "Drink potion", "Q"},
    });
}

dangine::Action action(Play play) { return g_actions.at(static_cast<std::size_t>(play)); }
