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

const sprites8::Sheet* characterSheet(Renderer& r, const std::string& id) {
    const nlohmann::json& db = characterDb();
    std::vector<std::string> paths;
    if (db.is_object() && db.contains("characters")) {
        const nlohmann::json& chars = db["characters"];
        std::string pick = id;
        if (pick == "random" && !chars.empty()) {
            auto it = chars.begin();
            std::advance(it, std::rand() % static_cast<int>(chars.size()));
            pick = it.key();
        }
        if (chars.contains(pick)) paths = chars[pick].get<std::vector<std::string>>();
        else log::warn("squadfare: no character '{}' in characters.json", id);
        paths.push_back(db.value("fallback", std::string("assets/sprites/test/placeholder.json")));
    } else {
        paths.push_back("assets/sprites/test/placeholder.json");
    }
    return sprites8::loadFirstSheet(r, paths);
}

const sprites8::Sheet* characterTorso(Renderer& r, const std::string& id) {
    const nlohmann::json& db = characterDb();
    if (!db.is_object() || !db.contains("torsos") || !db["torsos"].contains(id)) return nullptr;
    return sprites8::loadSheet(r, db["torsos"][id].get<std::string>());
}

} // namespace squadfare
