#include <dangine/editor/level_files.h>
#include <dangine/level_pos.h>
#include <dangine/levels.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>
#include <system_error>

#include <dangine/files.h>
#include <imgui.h>
#include <imgui_stdlib.h>

namespace dangine {

namespace fs = std::filesystem;
using json = nlohmann::json;
using ojson = nlohmann::ordered_json;

fs::path levelsDir() { return fs::path(executableDir()) / "assets" / "maps"; }

bool validLevelName(const std::string& name) {
    return !name.empty() && std::all_of(name.begin(), name.end(), [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
    });
}

bool levelExists(const std::string& name) {
    std::error_code ec;
    return validLevelName(name) && fs::is_regular_file(levelsDir() / levelFileName(name), ec);
}

namespace {

std::string readFile(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

// The game's words for a level (levels.h LevelFiles): its title, kind and size.
void describe(const json& j, LevelInfo& info) {
    info.title = readLevelMeta(j, info.name).title;
    info.kind = levelKindOf(j);
    info.dims = levelSizeOf(j);
}

std::string titleFromName(const std::string& name) {
    std::string out;
    bool upper = true;
    for (char c : name) {
        if (c == '_') {
            out += ' ', upper = true;
        } else {
            out += upper ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : c;
            upper = false;
        }
    }
    return out;
}

std::string timeText(fs::file_time_type t) {
    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(t);
    const std::time_t tt = std::chrono::system_clock::to_time_t(sys);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &tt);
#else
    localtime_r(&tt, &tm);
#endif
    char buf[32];
    std::strftime(buf, sizeof buf, "%Y-%m-%d %H:%M", &tm);
    return buf;
}

} // namespace

std::vector<LevelInfo> listLevels() {
    std::vector<LevelInfo> out;
    std::error_code ec;
    const fs::path dir = levelsDir();
    const fs::path source = sourceAssets() / "maps";
    for (const fs::directory_entry& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec) || e.path().extension() != levelFiles().extension) continue;
        LevelInfo info;
        info.name = e.path().stem().string();
        info.bytes = e.file_size(ec);
        info.modified = e.last_write_time(ec);
        info.inSource = !sourceAssets().empty() && fs::is_regular_file(source / e.path().filename(), ec);
        try {
            describe(json::parse(readFile(e.path())), info);
        } catch (const json::exception&) {
            info.kind = "?";
        }
        out.push_back(std::move(info));
    }
    std::sort(out.begin(), out.end(), [](const LevelInfo& a, const LevelInfo& b) { return a.name < b.name; });
    return out;
}

ojson newLevelTemplate(const NewLevelOptions& opts) {
    ojson j;
    j["name"] = opts.title.empty() ? "New Level" : opts.title;
    if (opts.kind == NewLevelOptions::Kind::Dungeon) {
        const int w = std::max(opts.width, 5), h = std::max(opts.height, 5);
        std::vector<std::string> grid(h, '#' + std::string(w - 2, '.') + '#');
        grid.front() = grid.back() = std::string(w, '#');
        const int midRow = h / 2;
        j["tileSize"] = 2.0;
        j["wallHeight"] = 3.0;
        j["textures"] = {{"wall", "assets/textures/brick.png"},
                         {"floor", "assets/textures/flagstone.png"},
                         {"ceiling", "assets/textures/planks.png"}};
        j["fog"] = {{"color", {0.02, 0.015, 0.03}}, {"start", 3.0}, {"end", 26.0}};
        j["ambient"] = {0.4, 0.4, 0.5};
        j["grid"] = grid;
        const double z = (midRow + 0.5) * 2.0; // the middle row's centre (tileSize 2)
        j["entities"] = ojson::array({{{"type", "player_start"}, {"pos", {5.0, z}}, {"yaw", 90.0}}, // facing east (+x), into the room
                                      {{"type", "exit"}, {"pos", {(w - 1.5) * 2.0, z}}}});
        return j;
    }
    const int size = std::max(opts.terrainSize, 16);
    const double cell = 2.0, centre = size * cell / 2.0;
    j["terrain"] = {{"size", size}, {"cellSize", cell},
                    {"seed", 1}, {"amplitude", 1.5}, {"wavelength", 40.0}, {"octaves", 3},
                    {"texture", "assets/textures/ground.png"}, {"uvScale", 4.0},
                    {"grassTint", {0.45, 0.55, 0.28}},
                    {"pathColor", {0.52, 0.44, 0.34}}};
    j["border"] = {{"width", 8.0}, {"height", 10.0}, {"wall", 6.0}};
    j["sky"] = {{"zenith", {0.13, 0.14, 0.17}},
                {"horizon", {0.4, 0.41, 0.4}},
                {"ground", {0.15, 0.16, 0.14}},
                {"clouds", 0.82},
                {"cloudColor", {0.5, 0.5, 0.52}},
                {"sunDisc", {0.62, 0.55, 0.45}}};
    j["fog"] = {{"start", 20.0}, {"end", 120.0}};
    j["sun"] = {{"direction", {0.6, 0.3, 0.35}}, {"color", {0.34, 0.3, 0.26}}};
    j["ambient"] = {0.3, 0.32, 0.37};
    j["flatten"] = ojson::array({{{"pos", {centre, centre}}, {"radius", 8.0}}});
    j["entities"] = ojson::array({{{"type", "player_start"}, {"pos", {centre, centre}}, {"yaw", 180.0}}});
    return j;
}

// ---- Recent files -------------------------------------------------------------------------

RecentLevels::RecentLevels(fs::path file) : file_(std::move(file)) {}

fs::path RecentLevels::defaultFile() { return fs::path(executableDir()) / "editor_recent.json"; }

void RecentLevels::load() {
    names_.clear();
    try {
        const json j = json::parse(readFile(file_));
        for (const json& n : j.value("recent", json::array())) {
            if (n.is_string() && validLevelName(n.get<std::string>()) && names_.size() < kMax) names_.push_back(n);
        }
    } catch (const json::exception&) {
    } // missing or broken: start empty
}

bool RecentLevels::save() const {
    std::ofstream f(file_, std::ios::binary);
    f << json{{"recent", names_}}.dump(2) << "\n";
    return f.good();
}

void RecentLevels::add(const std::string& name) {
    if (!validLevelName(name)) return;
    std::erase(names_, name);
    names_.insert(names_.begin(), name);
    if (names_.size() > kMax) names_.resize(kMax);
    save();
}

void RecentLevels::remove(const std::string& name) {
    if (std::erase(names_, name) > 0) save();
}

// ---- Dialogs --------------------------------------------------------------------------------

namespace {

// Opens the popup the first frame `open` is set; returns true on that frame (refresh state then).
bool beginModal(const char* id, bool& open, const ImVec2& size) {
    bool appearing = false;
    if (open && !ImGui::IsPopupOpen(id)) {
        ImGui::OpenPopup(id);
        appearing = true;
    }
    ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    return appearing;
}

int nameFilter(ImGuiInputTextCallbackData* data) {
    ImWchar& c = data->EventChar;
    if (c >= 'A' && c <= 'Z') c = static_cast<ImWchar>(c - 'A' + 'a');
    if (c == ' ' || c == '-') c = '_';
    return ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') ? 0 : 1;
}

} // namespace

bool openLevelDialog(bool& open, std::string& chosen) {
    static std::vector<LevelInfo> levels;
    static ImGuiTextFilter filter;
    static std::string selected;
    constexpr const char* kId = "Open level";
    if (beginModal(kId, open, ImVec2(620, 380))) {
        levels = listLevels();
        filter.Clear();
        if (std::none_of(levels.begin(), levels.end(), [](const LevelInfo& l) { return l.name == selected; })) selected.clear();
    }
    bool result = false;
    if (!ImGui::BeginPopupModal(kId, &open)) return false;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    filter.Draw("Filter", 200.0f);
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) levels = listLevels();

    const float footer = ImGui::GetFrameHeightWithSpacing() + ImGui::GetStyle().ItemSpacing.y;
    constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY |
                                       ImGuiTableFlags_Resizable | ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("levels", 5, kFlags, ImVec2(0, -footer))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("File", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Title", ImGuiTableColumnFlags_WidthStretch, 1.6f);
        ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthStretch, 0.8f);
        ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthStretch, 0.7f);
        ImGui::TableSetupColumn("Modified", ImGuiTableColumnFlags_WidthStretch, 1.1f);
        ImGui::TableHeadersRow();
        for (const LevelInfo& l : levels) {
            if (!filter.PassFilter(l.name.c_str()) && !filter.PassFilter(l.title.c_str())) continue;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const std::string label = l.name + (l.inSource ? "" : " *");
            if (ImGui::Selectable(label.c_str(), selected == l.name,
                                  ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowDoubleClick)) {
                selected = l.name;
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) result = true;
            }
            if (!l.inSource && ImGui::IsItemHovered()) ImGui::SetTooltip("Only next to the game, not in the source tree");
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(l.title.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(l.kind.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(l.dims.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(timeText(l.modified).c_str());
        }
        ImGui::EndTable();
    }
    ImGui::BeginDisabled(selected.empty());
    if (ImGui::Button("Open", ImVec2(100, 0)) || (!selected.empty() && ImGui::IsKeyPressed(ImGuiKey_Enter))) result = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) open = false;
    if (result) {
        chosen = selected;
        open = false;
    }
    if (!open) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return result;
}

namespace {
// The game's metadata fields (levels.h LevelFiles::meta) over `values`, edited in place; the
// New-level-only ones (newOnly) only when `creating`.
void metaFieldsUi(nlohmann::ordered_json& values, const std::string& defaultTitle, bool creating) {
    for (const LevelMetaField& f : levelFiles().meta) {
        if (f.newOnly && !creating) continue;
        ImGui::PushID(f.key.c_str());
        switch (f.kind) {
        case LevelMetaField::Kind::Text:
        case LevelMetaField::Kind::Paragraph: {
            std::string text = values.contains(f.key) && values[f.key].is_string() ? values[f.key].get<std::string>() : std::string();
            const bool changed = f.kind == LevelMetaField::Kind::Text
                                     ? ImGui::InputTextWithHint(f.label.c_str(), f.key == "title" ? defaultTitle.c_str() : "", &text)
                                     : ImGui::InputTextMultiline(f.label.c_str(), &text, ImVec2(0.0f, ImGui::GetTextLineHeight() * 4.0f));
            if (changed) values[f.key] = text;
            break;
        }
        case LevelMetaField::Kind::Choices: {
            ImGui::TextUnformatted(f.label.c_str());
            const nlohmann::ordered_json list = values.contains(f.key) && values[f.key].is_array() ? values[f.key] : nlohmann::ordered_json::array();
            for (const auto& [value, label] : f.choices) {
                bool on = std::find(list.begin(), list.end(), value) != list.end();
                ImGui::SameLine();
                if (ImGui::Checkbox(label.c_str(), &on)) { // written only once ticked (an untouched level keeps no empty list)
                    nlohmann::ordered_json next = nlohmann::ordered_json::array();
                    for (const auto& [v, l] : f.choices) // in the field's order
                        if (v == value ? on : std::find(list.begin(), list.end(), v) != list.end()) next.push_back(v);
                    values[f.key] = next;
                }
            }
            break;
        }
        case LevelMetaField::Kind::Size: {
            const nlohmann::ordered_json v = values.contains(f.key) ? values[f.key] : nlohmann::ordered_json();
            int size[2] = {f.initialSize.first, f.initialSize.second};
            if (v.is_array() && v.size() == 2 && v[0].is_number_integer() && v[1].is_number_integer()) size[0] = v[0].get<int>(), size[1] = v[1].get<int>();
            if (ImGui::InputInt2(f.label.c_str(), size)) values[f.key] = {std::clamp(size[0], 1, 4096), std::clamp(size[1], 1, 4096)};
            break;
        }
        }
        if (!f.help.empty()) ImGui::SetItemTooltip("%s", f.help.c_str());
        ImGui::PopID();
    }
}
} // namespace

bool newLevelDialog(bool& open, std::string& name, nlohmann::ordered_json& meta) {
    static char nameBuf[64] = "";
    static bool overwrite = false;
    constexpr const char* kId = "New level";
    if (beginModal(kId, open, ImVec2(460, 0))) {
        std::snprintf(nameBuf, sizeof nameBuf, "%s", name.c_str());
        meta = nlohmann::ordered_json::object();
        for (const LevelMetaField& f : levelFiles().meta) // the game's starting values (a world size)
            if (f.kind == LevelMetaField::Kind::Size) meta[f.key] = {f.initialSize.first, f.initialSize.second};
        overwrite = false;
    }
    if (!ImGui::BeginPopupModal(kId, &open, ImGuiWindowFlags_AlwaysAutoResize)) return false;
    bool result = false;
    if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
    ImGui::InputText("File name", nameBuf, sizeof nameBuf, ImGuiInputTextFlags_CallbackCharFilter, nameFilter);
    const std::string file = nameBuf;
    const std::string defaultTitle = file.empty() ? "New Level" : titleFromName(file);
    metaFieldsUi(meta, defaultTitle, true);

    const bool valid = validLevelName(file);
    const bool exists = valid && levelExists(file);
    if (!valid) {
        ImGui::TextDisabled(file.empty() ? "Name the file: a-z, 0-9 and _" : "Use a-z, 0-9 and _ only");
    } else if (exists) {
        ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f), "assets/maps/%s exists", levelFileName(file).c_str());
        ImGui::Checkbox("Overwrite it", &overwrite);
    } else {
        ImGui::TextDisabled("assets/maps/%s", levelFileName(file).c_str());
    }
    ImGui::Separator();
    ImGui::BeginDisabled(!valid || (exists && !overwrite));
    if (ImGui::Button("Create", ImVec2(100, 0))) {
        name = file;
        const bool titled = std::any_of(levelFiles().meta.begin(), levelFiles().meta.end(), [](const LevelMetaField& f) { return f.key == "title"; });
        if (titled && (!meta.contains("title") || meta["title"].get<std::string>().empty())) meta["title"] = defaultTitle;
        result = true;
        open = false;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) open = false;
    if (!open) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return result;
}

bool levelInfoDialog(bool& open, nlohmann::ordered_json& doc) {
    static nlohmann::ordered_json values;
    constexpr const char* kId = "Level info";
    if (beginModal(kId, open, ImVec2(460, 0))) {
        values = nlohmann::ordered_json::object();
        for (const LevelMetaField& f : levelFiles().meta)
            if (doc.contains(f.key)) values[f.key] = doc[f.key];
    }
    if (!ImGui::BeginPopupModal(kId, &open, ImGuiWindowFlags_AlwaysAutoResize)) return false;
    bool result = false;
    const std::string level = doc.value("_level", doc.value("name", std::string()));
    ImGui::TextDisabled("%s", levelFileName(level).c_str());
    const LevelMeta meta = readLevelMeta(nlohmann::json::parse(doc.dump()), level);
    ImGui::TextDisabled("Format %d: %s", meta.format, meta.format >= kLevelFormat ? "entities at their x, y, z" : "entities stand on the floor (older)");
    metaFieldsUi(values, titleFromName(level), false);
    ImGui::Separator();
    if (ImGui::Button("OK", ImVec2(100, 0))) {
        for (const auto& [key, value] : values.items()) {
            if (doc.contains(key) && doc[key] == value) continue;
            if (!doc.contains(key) && doc.contains("entities")) { // a new field goes with the others, above the entities
                nlohmann::ordered_json next = nlohmann::ordered_json::object();
                for (const auto& [k, v] : doc.items()) {
                    if (k == "entities") next[key] = value;
                    next[k] = v;
                }
                doc = std::move(next);
            } else {
                doc[key] = value;
            }
            result = true;
        }
        open = false;
    }
    ImGui::SetItemTooltip("Into the level's document: Save writes it");
    ImGui::SameLine();
    if (ImGui::Button("Cancel", ImVec2(100, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape)) open = false;
    if (!open) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    return result;
}

} // namespace dangine
