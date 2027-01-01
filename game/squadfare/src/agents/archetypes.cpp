#include "agents/archetypes.h"

#include "data/reflection.h"

#include <dangine/data_tables.h>

namespace squadfare {

using namespace dangine;

// The rows of the mobs table, a reflected field per column (data/reflection.cpp), kept in step with the
// table (an edit in the studio reaches mobs spawned from then on).
const std::vector<MobArchetype>& mobArchetypes() {
    registerSquadfareReflection();
    return tableRows<MobArchetype>("mobs");
}

const MobArchetype* findMobArchetype(std::string_view id) {
    for (const MobArchetype& a : mobArchetypes())
        if (a.id == id) return &a;
    return nullptr;
}

} // namespace squadfare
