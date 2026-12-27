#include "agents/player_archetypes.h"

#include <dangine/data_table.h>
#include <dangine/log.h>

namespace squadfare {

using namespace dangine;

namespace {
std::vector<PlayerArchetype> load(const std::string& path) {
    std::vector<PlayerArchetype> out;
    DataTable t;
    std::string error;
    if (!t.load(path, error)) {
        log::warn("squadfare: {}", error);
        return out;
    }
    for (int row = 0; row < t.rowCount(); ++row) {
        PlayerArchetype a;
        a.id = t.getString(row, "id");
        a.maxHealth = t.getInt(row, "max_health", a.maxHealth);
        a.visualType = t.getString(row, "visual_type");
        a.visualId = t.getString(row, "visual_id");
        out.push_back(std::move(a));
    }
    return out;
}

std::vector<PlayerArchetype>& table() {
    static std::vector<PlayerArchetype> all = load("assets/data/players.csv");
    return all;
}
} // namespace

const std::vector<PlayerArchetype>& playerArchetypes() { return table(); }

const PlayerArchetype* findPlayerArchetype(std::string_view id) {
    for (const PlayerArchetype& a : table())
        if (a.id == id) return &a;
    return table().empty() ? nullptr : &table().front();
}

void reloadPlayerArchetypes(const std::string& path) { table() = load(path); }

} // namespace squadfare
