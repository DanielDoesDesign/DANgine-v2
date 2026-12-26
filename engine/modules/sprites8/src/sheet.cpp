#include <dangine/sprites8/sheet.h>

#include <dangine/files.h>
#include <dangine/image.h>
#include <dangine/log.h>

#include <nlohmann/json.hpp>

#include <map>
#include <memory>

namespace dangine::sprites8 {

std::uint8_t Action::available() const {
    std::uint8_t bits = 0;
    for (int i = 0; i < kDirs; ++i)
        if (clips[static_cast<std::size_t>(i)].row >= 0 && clips[static_cast<std::size_t>(i)].frames > 0) bits |= dirBit(static_cast<Dir>(i));
    return bits;
}

const Action* Sheet::find(std::string_view action) const {
    for (const Action& a : actions)
        if (a.name == action) return &a;
    return nullptr;
}

glm::vec4 Sheet::uv(int row, int frame) const {
    if (width <= 0 || height <= 0) return {0.0f, 0.0f, 1.0f, 1.0f};
    const float u0 = static_cast<float>(frame * cellWidth) / static_cast<float>(width);
    const float v0 = static_cast<float>(row * cellHeight) / static_cast<float>(height);
    return {u0, v0, u0 + static_cast<float>(cellWidth) / static_cast<float>(width), v0 + static_cast<float>(cellHeight) / static_cast<float>(height)};
}

glm::vec2 Sheet::size() const {
    return glm::vec2(static_cast<float>(cellWidth), static_cast<float>(cellHeight)) / pixelsPerMetre;
}

float Sheet::lift() const { return -(static_cast<float>(cellHeight) - pivotY) / pixelsPerMetre; }

bool parseSheet(const nlohmann::json& doc, int atlasWidth, int atlasHeight, Sheet& out, std::string* error) {
    const auto fail = [&](std::string why) {
        if (error) *error = std::move(why);
        return false;
    };
    Sheet s;
    s.width = atlasWidth, s.height = atlasHeight;
    if (!doc.is_object() || !doc.contains("cell") || !doc["cell"].is_array() || doc["cell"].size() != 2)
        return fail("no \"cell\": [width, height]");
    s.cellWidth = doc["cell"][0].get<int>(), s.cellHeight = doc["cell"][1].get<int>();
    if (s.cellWidth <= 0 || s.cellHeight <= 0) return fail("cell size must be positive");
    s.pivotX = s.cellWidth * 0.5f, s.pivotY = static_cast<float>(s.cellHeight);
    if (doc.contains("pivot") && doc["pivot"].is_array() && doc["pivot"].size() == 2)
        s.pivotX = doc["pivot"][0].get<float>(), s.pivotY = doc["pivot"][1].get<float>();
    s.pixelsPerMetre = doc.value("pixelsPerMetre", 64.0f);
    if (s.pixelsPerMetre <= 0.0f) return fail("pixelsPerMetre must be positive");
    if (!doc.contains("actions") || !doc["actions"].is_object()) return fail("no \"actions\"");
    const int columns = s.width / s.cellWidth, rows = s.height / s.cellHeight;
    for (const auto& [name, a] : doc["actions"].items()) {
        Action action;
        action.name = name;
        action.fps = a.value("fps", 8.0f);
        action.loop = a.value("loop", true);
        if (!a.contains("clips") || !a["clips"].is_object()) return fail("action " + name + " has no clips");
        for (const auto& [dirName, clip] : a["clips"].items()) {
            const auto dir = dirFromName(dirName);
            if (!dir) return fail("action " + name + ": unknown direction " + dirName);
            Clip c{clip.value("row", -1), clip.value("frames", 0)};
            if (c.row < 0 || c.frames <= 0) return fail(name + "_" + dirName + ": needs a row and frames");
            if (columns > 0 && rows > 0 && (c.row >= rows || c.frames > columns))
                return fail(name + "_" + dirName + ": outside the atlas");
            action.clips[static_cast<std::size_t>(*dir)] = c;
        }
        if (!action.available()) return fail("action " + name + " has no directions");
        s.actions.push_back(std::move(action));
    }
    if (s.actions.empty()) return fail("no actions");
    out = std::move(s);
    return true;
}

const Sheet* loadSheet(Renderer& renderer, const std::string& jsonPath) {
    static std::map<std::string, std::unique_ptr<Sheet>, std::less<>> loaded; // nullptr: tried, failed
    if (auto it = loaded.find(jsonPath); it != loaded.end()) return it->second.get();
    std::unique_ptr<Sheet>& slot = loaded[jsonPath];
    bool ok = false;
    const std::string text = readTextAsset(jsonPath, &ok);
    if (!ok) return nullptr; // not there (the dev-only sheets): quietly
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.contains("image")) {
        log::warn("sprites8: {} is not a sheet", jsonPath);
        return nullptr;
    }
    const std::size_t slash = jsonPath.find_last_of("/\\");
    const std::string imagePath = (slash == std::string::npos ? "" : jsonPath.substr(0, slash + 1)) + doc["image"].get<std::string>();
    ImageData image = decodeImage(imagePath);
    if (!image.valid()) return nullptr; // decodeImage logged it
    auto sheet = std::make_unique<Sheet>();
    std::string error;
    if (!parseSheet(doc, image.width, image.height, *sheet, &error)) {
        log::warn("sprites8: {}: {}", jsonPath, error);
        return nullptr;
    }
    sheet->texture = uploadImage(renderer, image, imagePath);
    if (!sheet->texture) return nullptr;
    log::info("sprites8: {} ({} actions, {}x{} cells)", jsonPath, sheet->actions.size(), sheet->cellWidth, sheet->cellHeight);
    slot = std::move(sheet);
    return slot.get();
}

const Sheet* loadFirstSheet(Renderer& renderer, const std::vector<std::string>& jsonPaths) {
    for (const std::string& path : jsonPaths)
        if (const Sheet* s = loadSheet(renderer, path)) return s;
    return nullptr;
}

} // namespace dangine::sprites8
