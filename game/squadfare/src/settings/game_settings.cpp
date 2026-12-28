#include "settings/game_settings.h"

#include <dangine/cvar.h>
#include <dangine/files.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr const char* kFile = "assets/data/game_settings.json";
constexpr const char* kKeys[] = {"sf_zoom_min", "sf_zoom_max", "sf_zoom_default", "sf_res_cap"};
} // namespace

void registerGameSettings() {
    cvars().add("sf_zoom_min", "-2", "game setting: the play camera's closest zoom (pixel camera levels: 270 x 2^zoom lines)");
    cvars().add("sf_zoom_max", "1", "game setting: the play camera's farthest zoom (pixel camera levels)");
    cvars().add("sf_zoom_default", "0", "game setting: the zoom a level starts at (pixel camera levels)");
    cvars().add("sf_res_cap", "540", "game setting: the pixel camera's resolution cap (lines; the source's max_internal_resolution): past it the view grows, its texels with it");
    bool ok = false;
    const std::string text = readTextAsset(kFile, &ok);
    if (!ok) return;
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) return void(log::warn("game settings: {} does not parse", kFile));
    for (const char* key : kKeys)
        if (j.contains(key) && j[key].is_string()) cvars().set(key, j[key].get<std::string>());
}

bool saveGameSettings() {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    for (const char* key : kKeys)
        if (const CVar* v = cvars().find(key)) j[key] = v->value;
    const std::string text = j.dump(2) + "\n";
    std::vector<std::filesystem::path> files = {std::filesystem::path(executableDir()) / kFile};
    if (!sourceAssets().empty()) files.push_back(sourceAssets() / "data" / "game_settings.json"); // survives the next build's copy
    bool ok = true;
    for (const std::filesystem::path& f : files) {
        std::ofstream out(f, std::ios::binary);
        out << text;
        ok = ok && out.good();
    }
    return ok;
}

} // namespace squadfare
