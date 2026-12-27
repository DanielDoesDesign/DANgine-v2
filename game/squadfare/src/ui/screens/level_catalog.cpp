#include "ui/screens/level_catalog.h"

#include <dangine/files.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <filesystem>

namespace squadfare {

namespace fs = std::filesystem;

std::span<const GameType> gameTypes() {
    static constexpr std::array<GameType, 4> kTypes{{
        {"FreeRoam", "free"},
        {"War", "war"},
        {"CTF", "ctf"},
        {"Deathmatch", "deathmatch"},
    }};
    return kTypes;
}

bool LevelEntry::supports(const char* mode) const {
    return std::find(meta.modes.begin(), meta.modes.end(), mode) != meta.modes.end();
}

std::vector<LevelEntry> scanLevels() {
    std::vector<LevelEntry> out;
    const std::string ext = dangine::levelFiles().extension;
    std::error_code ec;
    const fs::path dir = fs::path(dangine::executableDir()) / "assets" / "maps";
    for (const fs::directory_entry& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file() || e.path().extension() != ext) continue;
        const std::string name = e.path().stem().string();
        bool ok = false;
        const std::string text = dangine::readTextAsset("assets/maps/" + e.path().filename().string(), &ok);
        if (!ok) continue;
        const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
        if (j.is_discarded()) {
            dangine::log::warn("level select: {} does not parse", name);
            continue;
        }
        out.push_back({name, dangine::readLevelMeta(j, name), j.value("launch_count", 0)});
    }
    std::sort(out.begin(), out.end(), [](const LevelEntry& a, const LevelEntry& b) { return a.name < b.name; });
    return out;
}

} // namespace squadfare
