// The editor's look: profiles of a font, a theme preset and the style's changes (editor_look.h).
#include <dangine/editor/editor_look.h>

#include <dangine/editor/editor.h>
#include <dangine/rich_text.h>
#include <dangine/settings_dialog.h>

#include <imgui.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace dangine {

namespace {

using json = nlohmann::json;

constexpr float kMinSize = 10.0f, kMaxSize = 32.0f, kMaxTabSize = 40.0f;
constexpr const char* kHinting[] = {"None", "Light", "Full"};

// The style's sizes on the Style page, in groups.
struct FloatField {
    const char* key;
    const char* label;
    float ImGuiStyle::*member;
    float min, max;
    const char* format;
};
struct Vec2Field {
    const char* key;
    const char* label;
    ImVec2 ImGuiStyle::*member;
    float min, max;
    const char* format;
};
struct Group {
    const char* name;
    std::vector<FloatField> floats;
    std::vector<Vec2Field> vecs;
    const char* help;
};

const std::vector<Group>& groups() {
    static const std::vector<Group> list = {
        {"Rounding",
         {{"window_rounding", "Windows", &ImGuiStyle::WindowRounding, 0, 14, "%.0f"},
          {"child_rounding", "Child panels", &ImGuiStyle::ChildRounding, 0, 14, "%.0f"},
          {"frame_rounding", "Fields and buttons", &ImGuiStyle::FrameRounding, 0, 12, "%.0f"},
          {"popup_rounding", "Popups and menus", &ImGuiStyle::PopupRounding, 0, 12, "%.0f"},
          {"tab_rounding", "Tabs", &ImGuiStyle::TabRounding, 0, 12, "%.0f"},
          {"grab_rounding", "Slider grabs", &ImGuiStyle::GrabRounding, 0, 12, "%.0f"},
          {"scrollbar_rounding", "Scrollbars", &ImGuiStyle::ScrollbarRounding, 0, 12, "%.0f"}},
         {},
         "Corner radius in pixels; 0 is square."},
        {"Borders",
         {{"window_border", "Windows", &ImGuiStyle::WindowBorderSize, 0, 2, "%.1f"},
          {"child_border", "Child panels", &ImGuiStyle::ChildBorderSize, 0, 2, "%.1f"},
          {"popup_border", "Popups and menus", &ImGuiStyle::PopupBorderSize, 0, 2, "%.1f"},
          {"frame_border", "Fields and buttons", &ImGuiStyle::FrameBorderSize, 0, 2, "%.1f"},
          {"tab_border", "Tabs", &ImGuiStyle::TabBorderSize, 0, 2, "%.1f"},
          {"tab_bar_border", "Under the tab bar", &ImGuiStyle::TabBarBorderSize, 0, 2, "%.1f"}},
         {},
         "Outline thickness in pixels; 0 hides it."},
        {"Spacing",
         {{"indent", "Tree indent", &ImGuiStyle::IndentSpacing, 0, 30, "%.0f"}},
         {{"window_padding", "Window padding", &ImGuiStyle::WindowPadding, 0, 20, "%.0f"},
          {"frame_padding", "Field padding", &ImGuiStyle::FramePadding, 0, 20, "%.0f"},
          {"item_spacing", "Between items", &ImGuiStyle::ItemSpacing, 0, 20, "%.0f"},
          {"item_inner_spacing", "Inside items", &ImGuiStyle::ItemInnerSpacing, 0, 20, "%.0f"},
          {"cell_padding", "Table cells", &ImGuiStyle::CellPadding, 0, 20, "%.0f"}},
         "Room around and between things, in pixels (x, y)."},
        {"Sizes",
         {{"scrollbar_size", "Scrollbar width", &ImGuiStyle::ScrollbarSize, 6, 24, "%.0f"},
          {"grab_min", "Slider grab", &ImGuiStyle::GrabMinSize, 4, 24, "%.0f"},
          {"alpha", "Opacity", &ImGuiStyle::Alpha, 0.3f, 1, "%.2f"},
          {"disabled_alpha", "Disabled opacity", &ImGuiStyle::DisabledAlpha, 0.1f, 1, "%.2f"}},
         {},
         "Scrollbars, slider grabs and how see-through the windows and disabled items are."},
        {"Alignment",
         {},
         {{"title_align", "Window titles", &ImGuiStyle::WindowTitleAlign, 0, 1, "%.2f"},
          {"button_align", "Button text", &ImGuiStyle::ButtonTextAlign, 0, 1, "%.2f"}},
         "0 left or top, 0.5 centred, 1 right or bottom."},
    };
    return list;
}

std::vector<LookProfile> g_profiles = {LookProfile{}};
int g_active = 0;
bool g_pending = false; // a change waits for the next frame (the atlas is not touched mid-frame)
bool g_dirty = false;   // saved once no slider is held
ImGuiLook g_look;
ImFont* g_tabFont = nullptr;
bool g_flipped = false; // the bar's light / dark switch: the other brightness's colours over the profile

LookProfile& active() { return g_profiles[static_cast<std::size_t>(g_active)]; }

void apply() {
    g_pending = false;
    const LookProfile& p = active();
    g_look.style = p.style;
    if (g_flipped) { // the colours of the other brightness, the profile's sizes kept
        const ImGuiStyle other = themePreset(isLightStyle(p.style) ? "Slate" : "Light");
        std::copy(std::begin(other.Colors), std::end(other.Colors), std::begin(g_look.style.Colors));
    }
    g_look.size = p.size;
    g_look.font = loadUiFont(p.font, p.hinting, false);
    g_look.bold = loadUiFont(p.font, p.hinting, true);
    g_look.italic = loadUiFont(p.font, p.hinting, false, true);
    g_tabFont = loadUiFont(p.tabFont, p.hinting, p.tabBold);
    if (!g_tabFont) g_tabFont = g_look.font; // no bold to be had (a test folder)
}

json colour(const ImVec4& c) { return json::array({c.x, c.y, c.z, c.w}); }

// The profile as saved: its sizes all, its colours only where they differ from the preset.
json saveProfile(const LookProfile& p) {
    json sizes = json::object();
    for (const Group& g : groups()) {
        for (const FloatField& f : g.floats) sizes[f.key] = p.style.*f.member;
        for (const Vec2Field& f : g.vecs) sizes[f.key] = json::array({(p.style.*f.member).x, (p.style.*f.member).y});
    }
    const ImGuiStyle preset = themePreset(p.theme);
    json colours = json::object();
    for (int i = 0; i < ImGuiCol_COUNT; ++i) {
        const ImVec4 &a = p.style.Colors[i], &b = preset.Colors[i];
        if (a.x != b.x || a.y != b.y || a.z != b.z || a.w != b.w) colours[ImGui::GetStyleColorName(i)] = colour(a);
    }
    return {{"name", p.name}, {"font", p.font}, {"size", p.size}, {"hinting", p.hinting}, {"theme", p.theme},
            {"tab_font", p.tabFont}, {"tab_size", p.tabSize}, {"tab_bold", p.tabBold}, {"sizes", sizes}, {"colours", colours}};
}

LookProfile loadProfile(const json& j) {
    LookProfile p;
    p.name = j.value("name", p.name);
    p.font = j.value("font", p.font);
    p.size = std::clamp(j.value("size", p.size), kMinSize, kMaxSize);
    p.hinting = std::clamp(j.value("hinting", p.hinting), 0, 2);
    p.theme = j.value("theme", p.theme);
    p.tabFont = j.value("tab_font", p.tabFont);
    p.tabSize = std::clamp(j.value("tab_size", p.tabSize), kMinSize, kMaxTabSize);
    p.tabBold = j.value("tab_bold", p.tabBold);
    p.style = themePreset(p.theme);
    if (const auto s = j.find("sizes"); s != j.end() && s->is_object()) {
        for (const Group& g : groups()) {
            for (const FloatField& f : g.floats)
                if (const auto v = s->find(f.key); v != s->end() && v->is_number()) p.style.*f.member = std::clamp(v->get<float>(), f.min, f.max);
            for (const Vec2Field& f : g.vecs)
                if (const auto v = s->find(f.key); v != s->end() && v->is_array() && v->size() == 2)
                    p.style.*f.member = ImVec2(std::clamp((*v)[0].get<float>(), f.min, f.max), std::clamp((*v)[1].get<float>(), f.min, f.max));
        }
    }
    if (const auto c = j.find("colours"); c != j.end() && c->is_object()) {
        for (int i = 0; i < ImGuiCol_COUNT; ++i)
            if (const auto v = c->find(ImGui::GetStyleColorName(i)); v != c->end() && v->is_array() && v->size() == 4)
                p.style.Colors[i] = ImVec4((*v)[0].get<float>(), (*v)[1].get<float>(), (*v)[2].get<float>(), (*v)[3].get<float>());
    }
    return p;
}

void save() {
    json list = json::array();
    for (const LookProfile& p : g_profiles) list.push_back(saveProfile(p));
    setEditorSettingsEntry("look", {{"active", g_active}, {"flipped", g_flipped}, {"profiles", list}});
}

// After a page's change: applied next frame, saved once no slider or picker is held.
void changed() {
    g_pending = true;
    g_dirty = true;
}
void saveWhenLetGo() {
    if (g_dirty && !ImGui::IsAnyItemActive()) {
        save();
        g_dirty = false;
    }
}

void setTheme(LookProfile& p, const std::string& theme) {
    p.theme = theme;
    p.style = themePreset(theme);
}

} // namespace

void loadEditorLook() {
    const json j = editorSettingsEntry("look");
    if (j.is_object() && j.contains("profiles") && j["profiles"].is_array() && !j["profiles"].empty()) {
        g_profiles.clear();
        for (const json& p : j["profiles"]) g_profiles.push_back(loadProfile(p));
        g_active = std::clamp(j.value("active", 0), 0, static_cast<int>(g_profiles.size()) - 1);
        g_flipped = j.value("flipped", false);
    }
    apply();
}

void applyPendingEditorLook() {
    if (g_pending) apply();
}

const ImGuiLook& editorLook() { return g_look; }
ImFont* editorTabFont() { return g_tabFont ? g_tabFont : g_look.font; }
float editorTabSize() { return active().tabSize; }

bool editorLookLight() { return isLightStyle(g_look.style); }

void toggleEditorLightDark() {
    g_flipped = !g_flipped;
    g_pending = true;
    save();
}

namespace {
int profileNamed(const char* name) {
    for (int i = 0; i < static_cast<int>(g_profiles.size()); ++i)
        if (g_profiles[static_cast<std::size_t>(i)].name == name) return i;
    return -1;
}
constexpr const char* kLight = " Light ", *kDark = " Dark ", *kDocked = " Docked ", *kLaptop = " Laptop ";
float buttonWidth(const char* label) { return ImGui::CalcTextSize(label).x + ImGui::GetStyle().FramePadding.x * 2.0f; }

// A bar button in its mode's colour (its own, whatever the theme), lighter when hovered.
bool modeButton(const char* label, ImVec4 colour, ImVec4 text, const char* tip) {
    const auto lift = [](ImVec4 c, float k) { return ImVec4(std::min(c.x + k, 1.0f), std::min(c.y + k, 1.0f), std::min(c.z + k, 1.0f), c.w); };
    ImGui::PushStyleColor(ImGuiCol_Button, colour);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, lift(colour, 0.12f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, lift(colour, 0.22f));
    ImGui::PushStyleColor(ImGuiCol_Text, text);
    const bool hit = ImGui::SmallButton(label);
    ImGui::PopStyleColor(4);
    ImGui::SetItemTooltip("%s", tip);
    return hit;
}
} // namespace

int editorLookDockedLaptop() {
    const int docked = profileNamed("Docked"), laptop = profileNamed("Laptop");
    if (docked < 0 || laptop < 0) return -1;
    return g_active == laptop ? 1 : 0;
}

void toggleEditorDockedLaptop() {
    const int state = editorLookDockedLaptop();
    if (state < 0) return;
    g_active = profileNamed(state == 1 ? "Docked" : "Laptop");
    g_pending = true;
    save();
}

float editorLookBarWidth() {
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    float w = buttonWidth(editorLookLight() ? kLight : kDark);
    if (editorLookDockedLaptop() >= 0) w += gap + buttonWidth(editorLookDockedLaptop() == 1 ? kLaptop : kDocked);
    return w;
}

void editorLookBarButtons() {
    const bool light = editorLookLight();
    if (modeButton(light ? kLight : kDark, light ? ImVec4(0.96f, 0.80f, 0.32f, 1.0f) : ImVec4(0.18f, 0.24f, 0.48f, 1.0f),
                   light ? ImVec4(0.12f, 0.10f, 0.05f, 1.0f) : ImVec4(0.90f, 0.93f, 1.0f, 1.0f),
                   "The editor is light / dark: a click switches. Your theme stays as it is (Settings > Look)."))
        toggleEditorLightDark(); // a quick switch over the theme
    const int profile = editorLookDockedLaptop();
    if (profile < 0) return;
    ImGui::SameLine();
    if (modeButton(profile == 1 ? kLaptop : kDocked, profile == 1 ? ImVec4(0.52f, 0.30f, 0.62f, 1.0f) : ImVec4(0.14f, 0.50f, 0.44f, 1.0f),
                   ImVec4(1.0f, 1.0f, 1.0f, 1.0f), "The editor's look profile, Docked or Laptop: a click switches (Settings > Look)."))
        toggleEditorDockedLaptop();
}

void editorLookPage() {
    bool dirty = false;

    settingsCell();
    ImGui::TextUnformatted("Profile");
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 9.0f);
    if (ImGui::BeginCombo("##profile", active().name.c_str())) {
        for (int i = 0; i < static_cast<int>(g_profiles.size()); ++i) {
            ImGui::PushID(i);
            if (ImGui::Selectable(g_profiles[static_cast<std::size_t>(i)].name.c_str(), i == g_active)) g_active = i, dirty = true;
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button("New")) {
        LookProfile copy = active();
        copy.name = "Profile " + std::to_string(g_profiles.size() + 1);
        g_profiles.push_back(copy);
        g_active = static_cast<int>(g_profiles.size()) - 1;
        dirty = true;
    }
    ImGui::SetItemTooltip("A new profile, copied from this one.");
    ImGui::SameLine();
    ImGui::BeginDisabled(g_profiles.size() < 2);
    if (ImGui::Button("Delete")) {
        g_profiles.erase(g_profiles.begin() + g_active);
        g_active = std::min(g_active, static_cast<int>(g_profiles.size()) - 1);
        dirty = true;
    }
    ImGui::EndDisabled();
    settingsHelp("Switch between setups, e.g. one for the laptop screen and one for a 1080p monitor.");

    LookProfile& p = active(); // New / Delete may have moved it
    settingsCell();
    ImGui::TextUnformatted("Name");
    char name[64];
    std::snprintf(name, sizeof(name), "%s", p.name.c_str());
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputText("##name", name, sizeof(name)) && name[0]) p.name = name, dirty = true;

    settingsCell();
    ImGui::TextUnformatted("Theme");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##theme", p.theme.c_str())) {
        for (const std::string& t : themePresets())
            if (ImGui::Selectable(t.c_str(), t == p.theme)) setTheme(p, t), dirty = true;
        ImGui::EndCombo();
    }
    settingsHelp("A starting point for the colours and shapes; the Style and Colours pages change it from there. Picking one again resets them.");

    settingsCell();
    ImGui::TextUnformatted("Font");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##font", p.font.c_str())) {
        for (const UiFontChoice& f : availableUiFonts())
            if (ImGui::Selectable(f.name.c_str(), f.name == p.font)) p.font = f.name, dirty = true;
        ImGui::EndCombo();
    }
    settingsHelp("The editor's text. Inter, DejaVu Sans, Roboto and Noto Sans come with the engine; installed Windows fonts are listed too.");

    settingsCell();
    ImGui::TextUnformatted("Size");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##size", &p.size, kMinSize, kMaxSize, "%.0f px", ImGuiSliderFlags_AlwaysClamp)) p.size = std::round(p.size), dirty = true;

    settingsCell();
    ImGui::TextUnformatted("Hinting");
    for (int h = 0; h < 3; ++h)
        if (ImGui::RadioButton(kHinting[h], &p.hinting, h)) dirty = true;
    settingsHelp("How letters snap to the pixel grid. Full is the sharpest at 100% scaling (1080p); Light keeps the letter shapes; None is the softest.");

    settingsCell();
    ImGui::TextUnformatted("Studio tabs");
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::BeginCombo("##tab_font", p.tabFont.c_str())) {
        for (const UiFontChoice& f : availableUiFonts())
            if (ImGui::Selectable(f.name.c_str(), f.name == p.tabFont)) p.tabFont = f.name, dirty = true;
        ImGui::EndCombo();
    }
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##tab_size", &p.tabSize, kMinSize, kMaxTabSize, "%.0f px", ImGuiSliderFlags_AlwaysClamp)) p.tabSize = std::round(p.tabSize), dirty = true;
    if (ImGui::Checkbox("Bold##tab_bold", &p.tabBold)) dirty = true;
    settingsHelp("The studio's tabs along the top (Level, Tables, UI...): their own font and size, centred.");

    settingsCell();
    ImGui::TextUnformatted("Preview");
    richText("Regular text, {b}bold text{/b}, {#66c2ff}colour{/} and {dim}dim{/}.");
    richText("{b}{#ffd250}0123456789{/}{/b} ms  {#78dc78}game{/}  {#ff8c5a}engine{/}");

    if (dirty) changed();
    saveWhenLetGo();
}

void editorStylePage() {
    ImGuiStyle& s = active().style;
    bool dirty = false;
    for (const Group& g : groups()) {
        for (const FloatField& f : g.floats) {
            settingsCell();
            ImGui::Text("%s: %s", g.name, f.label);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::PushID(f.key);
            dirty |= ImGui::SliderFloat("##v", &(s.*f.member), f.min, f.max, f.format, ImGuiSliderFlags_AlwaysClamp);
            ImGui::PopID();
        }
        for (const Vec2Field& f : g.vecs) {
            settingsCell();
            ImGui::Text("%s: %s", g.name, f.label);
            ImGui::SetNextItemWidth(-FLT_MIN);
            ImGui::PushID(f.key);
            dirty |= ImGui::SliderFloat2("##v", &(s.*f.member).x, f.min, f.max, f.format, ImGuiSliderFlags_AlwaysClamp);
            ImGui::PopID();
        }
        settingsHelp(g.help);
    }
    settingsCell();
    if (ImGui::Button("Reset to the theme")) {
        const ImGuiStyle preset = themePreset(active().theme);
        for (const Group& g : groups()) {
            for (const FloatField& f : g.floats) s.*f.member = preset.*f.member;
            for (const Vec2Field& f : g.vecs) s.*f.member = preset.*f.member;
        }
        dirty = true;
    }
    settingsHelp("The sizes back to the theme preset's (the colours stay).");
    if (dirty) changed();
    saveWhenLetGo();
}

void editorColoursPage() {
    static char filter[64] = "";
    ImGuiStyle& s = active().style;
    const ImGuiStyle preset = themePreset(active().theme);
    bool dirty = false;

    settingsCell();
    ImGui::TextUnformatted("Filter");
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint("##filter", "e.g. button, tab, text", filter, sizeof(filter));
    settingsCell();
    if (ImGui::Button("Reset all colours")) {
        std::copy(std::begin(preset.Colors), std::end(preset.Colors), std::begin(s.Colors));
        dirty = true;
    }
    settingsHelp("Every colour back to the theme preset's. A changed colour has a Reset button of its own.");

    auto lower = [](std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    };
    const std::string needle = lower(filter);
    for (int i = 0; i < ImGuiCol_COUNT; ++i) {
        const char* name = ImGui::GetStyleColorName(i);
        if (!needle.empty() && lower(name).find(needle) == std::string::npos) continue;
        settingsCell();
        ImGui::PushID(i);
        ImVec4& c = s.Colors[i];
        dirty |= ImGui::ColorEdit4("##c", &c.x, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        ImGui::TextUnformatted(name);
        const ImVec4& b = preset.Colors[i];
        if (c.x != b.x || c.y != b.y || c.z != b.z || c.w != b.w) {
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset")) c = b, dirty = true;
        }
        ImGui::PopID();
    }
    if (dirty) changed();
    saveWhenLetGo();
}

} // namespace dangine
