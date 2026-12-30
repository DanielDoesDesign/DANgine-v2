// The look of the engine's ImGui tooling (imgui_look.h).
#include <dangine/imgui_look.h>

#include <dangine/cvar.h>
#include <dangine/engine_menu.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/rich_text.h>
#include <dangine/settings_dialog.h>

#include <imgui_freetype.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <tuple>

namespace dangine {

namespace {

struct FontFile {
    const char* name;
    const char* file;
};
// The first is the default and the fallback.
constexpr FontFile kBundled[] = {{"Inter", "Inter.ttf"}, {"DejaVu Sans", "DejaVuSans.ttf"}, {"Roboto", "Roboto.ttf"}, {"Noto Sans", "NotoSans.ttf"}};
constexpr FontFile kWindows[] = {{"Segoe UI", "segoeui.ttf"}, {"Calibri", "calibri.ttf"}, {"Arial", "arial.ttf"}, {"Tahoma", "tahoma.ttf"}, {"Verdana", "verdana.ttf"}};

constexpr float kMinSize = 10.0f, kMaxSize = 32.0f;

unsigned int loaderFlags(int hinting, bool bold, bool italic) {
    unsigned int flags = hinting == 0 ? ImGuiFreeTypeLoaderFlags_NoHinting : hinting == 1 ? ImGuiFreeTypeLoaderFlags_LightHinting : 0u;
    if (italic) flags |= ImGuiFreeTypeLoaderFlags_Oblique; // slanted by FreeType: no italic file needed
    return bold ? flags | ImGuiFreeTypeLoaderFlags_Bold : flags;
}

ImVec4 rgb(int r, int g, int b, float a = 1.0f) { return ImVec4(r / 255.0f, g / 255.0f, b / 255.0f, a); }

// Flat and square: the engine's old style.
void retro(ImGuiStyle& s) {
    ImGui::StyleColorsDark(&s);
    s.WindowRounding = s.ChildRounding = s.FrameRounding = s.PopupRounding = 0.0f;
    s.GrabRounding = s.ScrollbarRounding = s.TabRounding = 0.0f;
    s.WindowBorderSize = 1.0f;
}

// A modern dark tool look: grey-blue panels, one blue accent, soft corners.
void slate(ImGuiStyle& s) {
    ImGui::StyleColorsDark(&s);
    s.WindowRounding = 6.0f, s.ChildRounding = 4.0f, s.FrameRounding = 4.0f, s.PopupRounding = 4.0f;
    s.GrabRounding = 4.0f, s.ScrollbarRounding = 6.0f, s.TabRounding = 4.0f;
    s.WindowBorderSize = 1.0f, s.FrameBorderSize = 0.0f, s.PopupBorderSize = 1.0f;
    s.WindowPadding = ImVec2(10, 10), s.FramePadding = ImVec2(8, 4), s.ItemSpacing = ImVec2(8, 6);
    ImVec4* c = s.Colors;
    const ImVec4 accent = rgb(66, 135, 245), accentHi = rgb(92, 156, 255), accentLo = rgb(48, 104, 196);
    c[ImGuiCol_Text] = rgb(220, 224, 232);
    c[ImGuiCol_TextDisabled] = rgb(120, 126, 138);
    c[ImGuiCol_WindowBg] = rgb(30, 33, 39);
    c[ImGuiCol_ChildBg] = rgb(30, 33, 39, 0.0f);
    c[ImGuiCol_PopupBg] = rgb(36, 40, 47, 0.98f);
    c[ImGuiCol_Border] = rgb(52, 57, 66);
    c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0.0f);
    c[ImGuiCol_FrameBg] = rgb(43, 47, 55);
    c[ImGuiCol_FrameBgHovered] = rgb(52, 57, 67);
    c[ImGuiCol_FrameBgActive] = rgb(60, 66, 78);
    c[ImGuiCol_TitleBg] = rgb(24, 26, 31);
    c[ImGuiCol_TitleBgActive] = rgb(28, 31, 37);
    c[ImGuiCol_TitleBgCollapsed] = rgb(24, 26, 31);
    c[ImGuiCol_MenuBarBg] = rgb(26, 29, 34);
    c[ImGuiCol_ScrollbarBg] = rgb(26, 29, 34);
    c[ImGuiCol_ScrollbarGrab] = rgb(62, 68, 80);
    c[ImGuiCol_ScrollbarGrabHovered] = rgb(76, 83, 97);
    c[ImGuiCol_ScrollbarGrabActive] = rgb(90, 98, 114);
    c[ImGuiCol_CheckMark] = accentHi;
    c[ImGuiCol_SliderGrab] = accent;
    c[ImGuiCol_SliderGrabActive] = accentHi;
    c[ImGuiCol_Button] = rgb(48, 53, 62);
    c[ImGuiCol_ButtonHovered] = accentLo;
    c[ImGuiCol_ButtonActive] = accent;
    c[ImGuiCol_Header] = rgb(48, 53, 62);
    c[ImGuiCol_HeaderHovered] = rgb(54, 76, 112);
    c[ImGuiCol_HeaderActive] = accentLo;
    c[ImGuiCol_Separator] = rgb(52, 57, 66);
    c[ImGuiCol_SeparatorHovered] = accentLo;
    c[ImGuiCol_SeparatorActive] = accent;
    c[ImGuiCol_ResizeGrip] = rgb(66, 135, 245, 0.2f);
    c[ImGuiCol_ResizeGripHovered] = rgb(66, 135, 245, 0.6f);
    c[ImGuiCol_ResizeGripActive] = accent;
    c[ImGuiCol_Tab] = rgb(36, 40, 47);
    c[ImGuiCol_TabHovered] = rgb(54, 76, 112);
    c[ImGuiCol_TabSelected] = rgb(44, 49, 58);
    c[ImGuiCol_TabSelectedOverline] = accent;
    c[ImGuiCol_TabDimmed] = rgb(30, 33, 39);
    c[ImGuiCol_TabDimmedSelected] = rgb(38, 42, 50);
    c[ImGuiCol_TabDimmedSelectedOverline] = rgb(66, 135, 245, 0.0f);
    c[ImGuiCol_DockingPreview] = rgb(66, 135, 245, 0.5f);
    c[ImGuiCol_DockingEmptyBg] = rgb(22, 24, 28);
    c[ImGuiCol_PlotLines] = accentHi;
    c[ImGuiCol_PlotHistogram] = accent;
    c[ImGuiCol_TableHeaderBg] = rgb(38, 42, 50);
    c[ImGuiCol_TableBorderStrong] = rgb(52, 57, 66);
    c[ImGuiCol_TableBorderLight] = rgb(44, 48, 56);
    c[ImGuiCol_TableRowBgAlt] = rgb(255, 255, 255, 0.03f);
    c[ImGuiCol_TextSelectedBg] = rgb(66, 135, 245, 0.35f);
    c[ImGuiCol_NavCursor] = accent;
}

// The engine's look as applied, and the cvar values it was applied from.
ImGuiLook g_engine;
std::string g_applied; // "theme|font|size"; empty: never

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

ImFont* loadUiFont(std::string_view name, int hinting, bool bold, bool italic) {
    const std::vector<UiFontChoice>& fonts = availableUiFonts();
    auto it = std::find_if(fonts.begin(), fonts.end(), [&](const UiFontChoice& f) { return f.name == name; });
    if (it == fonts.end()) it = fonts.begin();
    ImGuiIO& io = ImGui::GetIO();
    if (it == fonts.end() || !std::filesystem::exists(it->path)) { // no font files (a test folder): ImGui's own
        if (bold || italic) return nullptr;
        static ImFont* fallback = io.Fonts->AddFontDefaultVector();
        return fallback;
    }
    static std::map<std::tuple<std::string, int, bool, bool>, ImFont*> loaded;
    ImFont*& font = loaded[{it->path, hinting, bold, italic}];
    if (!font) {
        ImFontConfig config;
        config.FontLoaderFlags = loaderFlags(hinting, bold, italic);
        font = io.Fonts->AddFontFromFileTTF(it->path.c_str(), 16.0f, &config); // sizes are on demand
        if (!font) log::warn("ui look: could not load the font {}", it->path);
    }
    return font;
}

const std::vector<std::string>& themePresets() {
    static const std::vector<std::string> names = {"Retro", "Dark", "Light", "Classic", "Slate"};
    return names;
}

ImGuiStyle themePreset(std::string_view name) {
    ImGuiStyle s; // ImGui's default sizes
    if (name == "Dark") ImGui::StyleColorsDark(&s);
    else if (name == "Light") ImGui::StyleColorsLight(&s);
    else if (name == "Classic") ImGui::StyleColorsClassic(&s);
    else if (name == "Slate") slate(s);
    else retro(s);
    return s;
}

bool isLightStyle(const ImGuiStyle& style) {
    const ImVec4& bg = style.Colors[ImGuiCol_WindowBg];
    return 0.299f * bg.x + 0.587f * bg.y + 0.114f * bg.z > 0.5f;
}

LookScope::LookScope(const ImGuiLook& look) : saved_(ImGui::GetStyle()), savedBold_(richTextBold()), font_(look.font != nullptr) {
    ImGuiStyle& style = ImGui::GetStyle();
    style = look.style;
    style.FontSizeBase = look.size;
    style.FontScaleMain = 1.0f;
    if (font_) ImGui::PushFont(look.font, look.size);
    setRichTextBold(look.bold);
}

LookScope::~LookScope() {
    if (font_) ImGui::PopFont();
    ImGui::GetStyle() = saved_;
    setRichTextBold(savedBold_);
}

void registerEngineLook() {
    CVarRegistry& c = cvars();
    c.add("dev_theme", "Retro", "the engine's ImGui tooling (F12 menu, console, overlay): theme preset (Retro, Dark, Light, Classic, Slate)");
    c.add("dev_font", "Inter", "the engine's ImGui tooling: font (fonts/ next to the executable, or an installed Windows UI font)");
    c.add("dev_font_size", "16", "the engine's ImGui tooling: text size in pixels (10..32)");
    for (const char* cvar : {"dev_theme", "dev_font", "dev_font_size"}) persistEngineSetting(cvar);
    addEngineSettingsPage({"Look", [] {
        settingsChoice("dev_theme", "Theme", themePresets(), "Colours and shapes of the engine's menus, console and overlay. The editor has its own (its settings > Look).");
        std::vector<std::string> fonts;
        for (const UiFontChoice& f : availableUiFonts()) fonts.push_back(f.name);
        settingsChoice("dev_font", "Font", fonts, "Inter, DejaVu Sans, Roboto and Noto Sans come with the engine; installed Windows fonts are listed too.");
        settingsCell();
        ImGui::TextUnformatted("Text size");
        if (CVar* size = cvars().find("dev_font_size")) {
            float v = size->asFloat();
            ImGui::SetNextItemWidth(-FLT_MIN);
            if (ImGui::SliderFloat("##dev_font_size", &v, kMinSize, kMaxSize, "%.0f px", ImGuiSliderFlags_AlwaysClamp))
                cvars().set("dev_font_size", std::to_string(static_cast<int>(std::round(v))));
        }
    }});
}

void applyEngineLook() {
    const CVar* theme = cvars().find("dev_theme");
    const CVar* font = cvars().find("dev_font");
    const CVar* size = cvars().find("dev_font_size");
    const std::string key = (theme ? theme->value : "") + "|" + (font ? font->value : "") + "|" + (size ? size->value : "");
    if (key == g_applied) return;
    g_applied = key;
    g_engine.style = themePreset(theme ? theme->value : "Retro");
    g_engine.size = std::clamp(size ? size->asFloat() : 16.0f, kMinSize, kMaxSize);
    g_engine.font = loadUiFont(font ? font->value : "Inter");
    g_engine.bold = loadUiFont(font ? font->value : "Inter", 1, true);
    ImGuiStyle& style = ImGui::GetStyle();
    style = g_engine.style;
    style.FontSizeBase = g_engine.size;
    style.FontScaleMain = 1.0f;
    ImGui::GetIO().FontDefault = g_engine.font;
    setRichTextBold(g_engine.bold);
}

const ImGuiLook& engineLook() { return g_engine; }

} // namespace dangine
