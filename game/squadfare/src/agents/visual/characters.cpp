#include "agents/visual/characters.h"

#include <dangine/log.h>
#include <dangine/sprites8/sprites8.h>

#include <nlohmann/json.hpp>

#include <cstdlib>
#include <fstream>
#include <iterator>

namespace squadfare {

using namespace dangine;

namespace {
const nlohmann::json& characterDb() {
    static const nlohmann::json db = [] {
        std::ifstream f("assets/data/characters.json");
        nlohmann::json j = nlohmann::json::parse(f, nullptr, false);
        if (j.is_discarded()) log::warn("squadfare: assets/data/characters.json does not parse");
        return j;
    }();
    return db;
}
} // namespace

std::vector<std::string> characterIds() {
    std::vector<std::string> ids;
    const nlohmann::json& db = characterDb();
    if (db.is_object() && db.contains("characters")) {
        for (const auto& [id, sheets] : db["characters"].items()) ids.push_back(id);
    }
    ids.push_back("random");
    return ids;
}

std::vector<std::string> characterTypes() {
    std::vector<std::string> out;
    const nlohmann::json& db = characterDb();
    if (db.is_object() && db.contains("types") && db["types"].is_object())
        for (const auto& [type, ids] : db["types"].items()) out.push_back(type);
    return out;
}

const sprites8::Sheet* characterSheet(Renderer& r, const std::string& id, const std::string& type) {
    const nlohmann::json& db = characterDb();
    if (!db.is_object() || !db.contains("characters")) return nullptr;
    const nlohmann::json& chars = db["characters"];
    std::string pick = id;
    if (pick == "random") { // within its type, as each source database; every character when the type has no list
        std::vector<std::string> pool;
        if (db.contains("types") && db["types"].contains(type)) pool = db["types"][type].get<std::vector<std::string>>();
        if (pool.empty())
            for (const auto& [key, sheets] : chars.items()) pool.push_back(key);
        if (pool.empty()) return nullptr;
        pick = pool[static_cast<std::size_t>(std::rand()) % pool.size()];
    }
    if (!chars.contains(pick)) {
        log::warn("squadfare: no character '{}' in characters.json", pick);
        return nullptr;
    }
    return sprites8::loadFirstSheet(r, chars[pick].get<std::vector<std::string>>());
}

} // namespace squadfare
