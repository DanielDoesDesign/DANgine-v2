// The editor's look: UI text profiles drawn by FreeType (editor_look.h).
#include <dangine/editor/editor_look.h>

#include <dangine/editor/editor.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/rich_text.h>
#include <dangine/settings_dialog.h>

#include <imgui.h>
#include <imgui_freetype.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <tuple>

namespace dangine {

namespace {

using json = nlohmann::json;

constexpr float kMinSize = 10.0f, kMaxSize = 32.0f;
constexpr const char* kHinting[] = {"None", "Light", "Full"};

struct FontFile {
    const char* name;
    const char* file;
};
// The first is the default and the fallback.
constexpr FontFile kBundled[] = {{"Inter", "Inter.ttf"}, {"DejaVu Sans", "DejaVuSans.ttf"}, {"Roboto", "Roboto.ttf"}, {"Noto Sans", "NotoSans.ttf"}};
constexpr FontFile kWindows[] = {{"Segoe UI", "segoeui.ttf"}, {"Calibri", "calibri.ttf"}, {"Arial", "arial.ttf"}, {"Tahoma", "tahoma.ttf"}, {"Verdana", "verdana.ttf"}};

std::vector<LookProfile> g_profiles = {LookProfile{}};
int g_active = 0;
bool g_pending = false; // a change waits for the next frame (the atlas is not touched mid-frame)

unsigned int loaderFlags(int hinting, bool bold) {
    unsigned int flags = hinting == 0 ? ImGuiFreeTypeLoaderFlags_NoHinting : hinting == 1 ? ImGuiFreeTypeLoaderFlags_LightHinting : 0u;
    return bold ? flags | ImGuiFreeTypeLoaderFlags_Bold : flags;
}

// Loaded fonts by (path, hinting, bold): a font is added to the atlas once; its sizes are on demand.
ImFont* loadFont(const std::string& path, int hinting, bool bold) {
    static std::map<std::tuple<std::string, int, bool>, ImFont*> loaded;
    ImFont*& font = loaded[{path, hinting, bold}];
    if (!font) {
        ImFontConfig config;
        config.FontLoaderFlags = loaderFlags(hinting, bold);
        font = ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str(), 16.0f, &config) /* sizes are on demand */;
        if (!font) log::warn("editor look: could not load the font {}", path);
    }
    return font;
}

void apply() {
    g_pending = false;
    const LookProfile& p = g_profiles[static_cast<std::size_t>(g_active)];
    const std::vector<UiFontChoice>& fonts = availableUiFonts();
    auto it = std::find_if(fonts.begin(), fonts.end(), [&](const UiFontChoice& f) { return f.name == p.font; });
    if (it == fonts.end()) it = fonts.begin();
    ImGuiIO& io = ImGui::GetIO();
    if (ImFont* font = it != fonts.end() && std::filesystem::exists(it->path) ? loadFont(it->path, p.hinting, false) : nullptr) {
        io.FontDefault = font;
        setRichTextBold(loadFont(it->path, p.hinting, true));
    } else { // no font files (a test folder): ImGui's own
        static ImFont* fallback = io.Fonts->AddFontDefaultVector();
        io.FontDefault = fallback;
        setRichTextBold(nullptr);
    }
    ImGuiStyle& style = ImGui::GetStyle();
    style.FontSizeBase = p.size;
    style.FontScaleMain = 1.0f;
}

void save() {
    json list = json::array();
    for (const LookProfile& p : g_profiles) list.push_back({{"name", p.name}, {"font", p.font}, {"size", p.size}, {"hinting", p.hinting}});
    setEditorSettingsEntry("look", {{"active", g_active}, {"profiles", list}});
}

} // namespace

const std::vector<UiFontChoice>& availableUiFonts() {
    static const std::vector<UiFontChoice> fonts = [] {
        std::vector<UiFontChoice> list;
        const std::filesystem::path dir = std::filesystem::path(executableDir()) / "fonts";
        for (const FontFile& f : kBundled) list.push_back({f.name, (dir / f.file).string()});
        if (const char* windows = std::getenv("WINDIR")) {
            for (const FontFile& f : kWindows) {
                const std::filesystem::path path = std::filesystem::path(windows) / "Fonts" / f.file;
                std::error_code ec;
                if (std::filesystem::is_regular_file(path, ec)) list.push_back({f.name, path.string()});
            }
        }
        return list;
    }();
    return fonts;
}

void loadEditorLook() {
    const json j = editorSettingsEntry("look");
    if (j.is_object() && j.contains("profiles") && j["profiles"].is_array() && !j["profiles"].empty()) {
        g_profiles.clear();
        for (const json& p : j["profiles"]) {
            LookProfile profile;
            profile.name = p.value("name", profile.name);
            profile.font = p.value("font", profile.font);
            profile.size = std::clamp(p.value("size", profile.size), kMinSize, kMaxSize);
            profile.hinting = std::clamp(p.value("hinting", profile.hinting), 0, 2);
            g_profiles.push_back(profile);
        }
        g_active = std::clamp(j.value("active", 0), 0, static_cast<int>(g_profiles.size()) - 1);
    }
    apply();
}

void applyPendingEditorLook() {
    if (g_pending) apply();
}

void editorLookPage() {
    bool changed = false;
    LookProfile& active = g_profiles[static_cast<std::size_t>(g_active)];

    settingsCell();
    ImGui::TextUnformatted("Profile");
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 9.0f);
    if (ImGui::BeginCombo("##profile", active.name.c_str())) {
        for (int i = 0; i < static_cast<int>(g_profiles.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(g_profiles[static_cast<std::size_t>(i)].name.c_str(), i == g_active)) g_active = i, changed = true;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New")) {
        LookProfile copy = active;
        copy.name = "Profile " + std::to_string(g_profiles.size() + 1);
        g_profiles.push_back(copy);
        g_active = static_cast<int>(g_profiles.size()) - 1;
        changed = true;
    }
    ImGui::SetItemTooltip("A new profile, copied from this one.");
    ImGui::SameLine();
    ImGui::BeginDisabled(g_profiles.size() < 2);
    if (ImGui::Button("Delete")) {
        g_profiles.erase(g_profiles.begin() + g_active);
        g_active = std::min(g_active, static_cast<int>(g_profiles.size()) - 1);
        changed = true;
    }
    ImGui::EndDisabled();
    settingsHelp("Switch between setups, e.g. one for the laptop screen and one for a 1080p monitor.");

    LookProfile& p = g_profiles[static_cast<std::size_t>(g_active)]; // New / Delete may have moved it
    settingsCell();
    ImGui::TextUnformatted("Name");
    char name[64];
    std::snprintf(name, sizeof(name), "%s", p.name.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##name", name, sizeof(name)) && name[0]) p.name = name, changed = true;

    settingsCell();
    ImGui::TextUnformatted("Font");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##font", p.font.c_str())) {
        for (const UiFontChoice& f : availableUiFonts())
            if (ImGui::Selectable(f.name.c_str(), f.name == p.font)) p.font = f.name, changed = true;
        ImGui::EndCombo();
    }
    settingsHelp("The editor's text. Inter, DejaVu Sans, Roboto and Noto Sans come with the engine; installed Windows fonts are listed too.");

    settingsCell();
    ImGui::TextUnformatted("Size");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##size", &p.size, kMinSize, kMaxSize, "%.0f px", ImGuiSliderFlags_AlwaysClamp)) p.size = std::round(p.size), changed = true;

    settingsCell();
    ImGui::TextUnformatted("Hinting");
    for (int h = 0; h < 3; ++h)
        if (ImGui::RadioButton(kHinting[h], &p.hinting, h)) changed = true;
    settingsHelp("How letters snap to the pixel grid. Full is the sharpest at 100% scaling (1080p); Light keeps the letter shapes; None is the softest.");

    settingsCell();
    ImGui::TextUnformatted("Preview");
    richText("Regular text, {b}bold text{/b}, {#66c2ff}colour{/} and {dim}dim{/}.");
    richText("{b}{#ffd250}0123456789{/}{/b} ms  {#78dc78}game{/}  {#ff8c5a}engine{/}");

    if (changed) {
        g_pending = true;
        save();
    }
}

} // namespace dangine
