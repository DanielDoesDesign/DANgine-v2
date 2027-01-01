#include "agents/player_archetypes.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>

namespace squadfare {

using namespace dangine;

// the players table, kept in step with the table (data/reflection.cpp reflects it).
const std::vector<PlayerArchetype>& playerArchetypes() {
    registerSquadfareReflection();
    return tableRows<PlayerArchetype>("players");
}

const PlayerArchetype* findPlayerArchetype(std::string_view id) {
    for (const PlayerArchetype& a : playerArchetypes())
        if (a.id == id) return &a;
    return playerArchetypes().empty() ? nullptr : &playerArchetypes().front();
}

} // namespace squadfare
