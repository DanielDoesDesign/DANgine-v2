// The studio's Assets tab (asset_viewer.h).
#include <dangine/editor/asset_viewer.h>

#include <dangine/assets.h>
#include <dangine/camera.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/frames.h>
#include <dangine/files.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>

namespace fs = std::filesystem;

namespace dangine {

namespace {

enum class Kind { Image, Sheet, Model };
const char* kKindNames[] = {"image", "sheet", "model"};

struct Entry {
    std::string name; // from the executable's folder (assets/... or assets_dev/...), '/' separated
    Kind kind = Kind::Image;
    bool animated = false; // a sheet with actions
};

struct SheetClip {
    std::string name;
    int row = 0, frames = 1;
};
struct Action {
    std::string name;
    float fps = 8.0f;
    bool loop = true;
    std::vector<SheetClip> clips;
};
struct Sheet {
    std::string image; // from the executable's folder
    int cellW = 0, cellH = 0, pivotX = 0, pivotY = 0;
    float pixelsPerMetre = 0.0f;
    std::vector<Action> actions;
};

struct State {
    std::vector<Entry> entries;
    bool scanned = false;
    std::string filter, picked;
    int show = 0; // 0 all, 1 2D, 2 3D, 3 animated sheets
    // 2D
    float zoom = 0.0f; // texels to pixels (0: fit on the next frame)
    ImVec2 pan{0.0f, 0.0f}; // the picture moved from the centre (middle drag), in pixels
    bool panning = false;
    bool grid = true, cells = true, playing = true, loop = true, allClips = false;
    float speed = 1.0f; // the clip player's rate
    int clipView = 0; // a sheet: 0 the whole image, 1 a clip
    int action = 0, clip = 0, frame = 0;
    float clock = 0.0f;
    Sheet sheet;
    std::string sheetOf; // the entry `sheet` was read for
    int imageW = 0, imageH = 0;
    // 3D
    float yaw = 0.6f, pitch = -0.35f, distance = 0.0f; // distance 0: fit on the next render
    bool wire = false, spin = false;
    glm::vec2 viewSize{512.0f};
    TextureHandle target = 0;
    glm::ivec2 targetSize{0};
    std::uint64_t renders = 0;
    std::string modelInfo;
    nlohmann::json modelJson; // the same, for ed_asset --json
    bool probe = false;   // ed_asset probe: count the model's pixels on the next render
    double drawn = -1.0;  // the share of the view's pixels the model covered (the probe)
};
State& st() {
    static State s;
    return s;
}

fs::path baseDir() { return fs::path(executableDir()); }
const char* kRoots[] = {"assets", "assets_dev"}; // assets_dev: dev-only, git-ignored (the agents' sheets)

// A PNG's size from its header (IHDR), without decoding it.
bool pngSize(const fs::path& path, int& w, int& h) {
    std::ifstream in(path, std::ios::binary);
    unsigned char b[24];
    if (!in.read(reinterpret_cast<char*>(b), 24) || b[1] != 'P' || b[2] != 'N' || b[3] != 'G') return false;
    w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
    h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
    return true;
}

bool readSheet(const std::string& name, Sheet& out) {
    std::ifstream in(baseDir() / name);
    const nlohmann::json j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_object() || !j.contains("image") || !j.contains("cell")) return false;
    out = {};
    out.image = (fs::path(name).parent_path() / j.value("image", std::string())).generic_string();
    const auto& cell = j["cell"];
    if (!cell.is_array() || cell.size() < 2) return false;
    out.cellW = cell[0].get<int>(), out.cellH = cell[1].get<int>();
    if (const auto p = j.find("pivot"); p != j.end() && p->is_array() && p->size() >= 2) out.pivotX = (*p)[0].get<int>(), out.pivotY = (*p)[1].get<int>();
    out.pixelsPerMetre = j.value("pixelsPerMetre", 0.0f);
    if (const auto acts = j.find("actions"); acts != j.end() && acts->is_object()) {
        for (const auto& [an, a] : acts->items()) {
            Action act{an, a.value("fps", 0.0f), a.value("loop", true), {}};
            if (act.fps <= 0.0f) act.fps = 8.0f; // 0 in the file: driven by the game (aim); shown at 8
            if (const auto clips = a.find("clips"); clips != a.end() && clips->is_object())
                for (const auto& [cn, c] : clips->items()) act.clips.push_back({cn, c.value("row", 0), std::max(1, c.value("frames", 1))});
            out.actions.push_back(std::move(act));
        }
    }
    return out.cellW > 0 && out.cellH > 0;
}

// Loop is one setting for every sheet (not the action's own), kept in editor_settings.json.
void setLoop(bool on) {
    st().loop = on;
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    setEditorSettingsEntry("asset_viewer", {{"loop", on}});
}

void scan() {
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        if (const nlohmann::json j = editorSettingsEntry("asset_viewer"); j.is_object()) st().loop = j.value("loop", true);
    }
    State& s = st();
    s.entries.clear();
    for (const char* root : kRoots) {
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(baseDir() / root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string name = fs::relative(it->path(), baseDir(), ec).generic_string();
        if (ext == ".png") s.entries.push_back({name, Kind::Image});
        else if (ext == ".obj" || ext == ".vox") s.entries.push_back({name, Kind::Model});
        else if (ext == ".json") {
            Sheet sh;
            if (readSheet(name, sh)) s.entries.push_back({name, Kind::Sheet, !sh.actions.empty()});
        }
    }
    }
    std::sort(s.entries.begin(), s.entries.end(), [](const Entry& a, const Entry& b) { return a.name < b.name; });
    s.scanned = true;
}

const Entry* pickedEntry() {
    State& s = st();
    for (const Entry& e : s.entries)
        if (e.name == s.picked) return &e;
    return nullptr;
}

void pick(const std::string& name) {
    State& s = st();
    if (!s.scanned) scan();
    s.picked = name;
    if (!pickedEntry()) s.picked = "assets/" + name; // a name under assets/ may leave the root out
    s.zoom = 0.0f, s.pan = {0.0f, 0.0f}, s.distance = 0.0f, s.action = s.clip = s.frame = 0, s.clock = 0.0f, s.clipView = 0, s.playing = true;
    s.sheetOf.clear();
    s.imageW = s.imageH = 0;
    const Entry* e = pickedEntry();
    if (!e) return;
    if (e->kind == Kind::Sheet && readSheet(e->name, s.sheet)) {
        s.sheetOf = e->name, s.clipView = s.sheet.actions.empty() ? 0 : 1;
    }
    const std::string image = e->kind == Kind::Sheet ? s.sheet.image : e->name;
    if (e->kind != Kind::Model) pngSize(baseDir() / image, s.imageW, s.imageH);
}

std::string imageOf(const Entry& e) { return e.kind == Kind::Sheet ? st().sheet.image : e.name; }

void checkerboard(ImDrawList* dl, ImVec2 a, ImVec2 b, float cell) {
    dl->AddRectFilled(a, b, IM_COL32(52, 52, 56, 255));
    for (float y = a.y; y < b.y; y += cell)
        for (float x = a.x + (static_cast<int>((y - a.y) / cell) % 2) * cell; x < b.x; x += cell * 2.0f)
            dl->AddRectFilled({x, y}, {std::min(x + cell, b.x), std::min(y + cell, b.y)}, IM_COL32(70, 70, 76, 255));
}

// The 2D view: the whole image (cells, pixel grid) or one clip's frame, big, with the pivot.
void view2D(Scene* scene, Renderer* r, const Entry& e) {
    State& s = st();
    const std::string image = imageOf(e);
    const TextureHandle tex = scene && r ? scene->assets.texture(*r, image) : 0;
    const ImTextureID id = static_cast<ImTextureID>(r && tex ? r->imguiTexture(tex) : 0);
    if (!id || s.imageW <= 0) return ImGui::TextDisabled("Cannot load %s", image.c_str());
    const bool sheet = e.kind == Kind::Sheet && s.sheetOf == e.name;

    if (sheet && !s.sheet.actions.empty()) {
        ImGui::RadioButton("Sheet", &s.clipView, 0);
        ImGui::SameLine();
        ImGui::RadioButton("Clip", &s.clipView, 1);
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
    float zoom = s.zoom > 0.0f ? s.zoom : 1.0f;
    if (ImGui::SliderFloat("##zoom", &zoom, 0.25f, 48.0f, "%.2gx", ImGuiSliderFlags_Logarithmic)) s.zoom = zoom;
    ImGui::SetItemTooltip("Zoom (the mouse wheel over the picture; a middle drag pans, a middle double click centres)");
    ImGui::SameLine();
    if (ImGui::Button("Fit")) s.zoom = 0.0f, s.pan = {0.0f, 0.0f};
    ImGui::SameLine();
    if (ImGui::Button("1:1")) s.zoom = 1.0f, s.pan = {0.0f, 0.0f};
    ImGui::SameLine();
    ImGui::Checkbox("Pixel grid", &s.grid);
    if (sheet && !s.clipView) {
        ImGui::SameLine();
        ImGui::Checkbox("Cells", &s.cells);
    }

    struct Panel {
        int u0 = 0, v0 = 0; // the shown texels' corner
        std::string label;  // a direction's name (All directions)
    };
    std::vector<Panel> panels; // side by side
    const int u0 = 0, v0 = 0;
    int uw = s.imageW, vh = s.imageH; // each panel's texels
    if (sheet && s.clipView) {
        s.action = std::clamp(s.action, 0, static_cast<int>(s.sheet.actions.size()) - 1);
        const Action& act = s.sheet.actions[static_cast<std::size_t>(s.action)];
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        if (ImGui::BeginCombo("Action", act.name.c_str())) {
            for (int i = 0; i < static_cast<int>(s.sheet.actions.size()); ++i)
                if (ImGui::Selectable(s.sheet.actions[static_cast<std::size_t>(i)].name.c_str(), i == s.action))
                    s.action = i, s.clip = s.frame = 0, s.playing = true;
            ImGui::EndCombo();
        }
        if (act.clips.empty()) return ImGui::TextDisabled("No clips");
        s.clip = std::clamp(s.clip, 0, static_cast<int>(act.clips.size()) - 1);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
        if (ImGui::BeginCombo("Clip", act.clips[static_cast<std::size_t>(s.clip)].name.c_str())) {
            for (int i = 0; i < static_cast<int>(act.clips.size()); ++i)
                if (ImGui::Selectable(act.clips[static_cast<std::size_t>(i)].name.c_str(), i == s.clip)) s.clip = i, s.frame = 0;
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("All directions", &s.allClips)) s.zoom = 0.0f;
        const SheetClip& c = act.clips[static_cast<std::size_t>(s.clip)];
        // The longest clip sets the frame range when every direction plays together.
        int frames = c.frames;
        if (s.allClips)
            for (const SheetClip& o : act.clips) frames = std::max(frames, o.frames);
        if (ImGui::Button(s.playing ? "Pause" : "Play")) {
            s.playing = !s.playing;
            if (s.playing && !s.loop && s.frame >= frames - 1) s.frame = 0; // replay a finished one-shot
        }
        ImGui::SameLine();
        if (ImGui::ArrowButton("##prev", ImGuiDir_Left)) s.playing = false, s.frame = (s.frame + frames - 1) % frames;
        ImGui::SameLine();
        if (ImGui::ArrowButton("##next", ImGuiDir_Right)) s.playing = false, s.frame = (s.frame + 1) % frames;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.0f);
        ImGui::SliderInt("Frame", &s.frame, 0, frames - 1);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 6.0f);
        ImGui::SliderFloat("Speed", &s.speed, 0.1f, 4.0f, "%.2gx", ImGuiSliderFlags_Logarithmic);
        ImGui::SameLine();
        if (bool loop = s.loop; ImGui::Checkbox("Loop", &loop)) setLoop(loop);
        ImGui::SetItemTooltip("Every sheet's clips loop (one setting for all, kept in editor_settings.json)");
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f fps%s, row %d", act.fps, act.loop ? "" : " (one-shot)", c.row);
        if (s.playing) {
            editor::keepFramesComing(); // the clip plays without input
            const float step = 1.0f / (act.fps * std::max(0.01f, s.speed));
            s.clock += ImGui::GetIO().DeltaTime;
            while (s.clock >= step) {
                s.clock -= step;
                if (s.frame + 1 < frames) ++s.frame;
                else if (s.loop) s.frame = 0;
                else s.playing = false, s.clock = 0.0f; // a one-shot holds its last frame
            }
        }
        s.frame = std::clamp(s.frame, 0, frames - 1);
        uw = s.sheet.cellW, vh = s.sheet.cellH;
        if (s.allClips)
            for (const SheetClip& o : act.clips) panels.push_back({std::min(s.frame, o.frames - 1) * uw, o.row * vh, o.name});
        else panels.push_back({s.frame * uw, c.row * vh, {}});
    }
    if (panels.empty()) panels.push_back({u0, v0, {}});

    const int n = static_cast<int>(panels.size());
    const bool labels = !panels.front().label.empty();
    const float gap = n > 1 ? ImGui::GetFontSize() : 0.0f, labelH = labels ? ImGui::GetFontSize() * 1.4f : 0.0f;
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (s.zoom <= 0.0f)
        s.pan = {0.0f, 0.0f}, s.zoom = std::max(0.25f, std::floor(std::min((avail.x - gap * (n - 1)) / (uw * n), (avail.y - labelH) / vh) * 0.9f * 4.0f) / 4.0f);
    ImGui::BeginChild("##canvas2d", ImVec2(0, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    const ImVec2 corner = ImGui::GetCursorScreenPos(), room = ImGui::GetContentRegionAvail();
    // Centred, then moved by the pan. The wheel zooms about the cursor; a middle drag pans.
    const auto originAt = [&](float zoomNow) {
        const ImVec2 t(uw * zoomNow * n + gap * (n - 1), vh * zoomNow + labelH);
        return ImVec2(corner.x + (room.x - t.x) * 0.5f + s.pan.x, corner.y + (room.y - t.y) * 0.5f + s.pan.y);
    };
    if (ImGui::IsWindowHovered()) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseWheel != 0.0f) {
            const ImVec2 m = io.MousePos, before = originAt(s.zoom);
            const float z = std::clamp(s.zoom * std::pow(1.25f, io.MouseWheel), 0.25f, 48.0f);
            const ImVec2 after = originAt(z);
            // The texel under the cursor stays there: the origin moves by the zoom's change about the cursor.
            s.pan.x += (m.x - (m.x - before.x) * z / s.zoom) - after.x;
            s.pan.y += (m.y - (m.y - before.y) * z / s.zoom) - after.y;
            s.zoom = z;
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) s.panning = true;
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Middle)) s.pan = {0.0f, 0.0f};
    }
    if (s.panning) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Middle)) s.pan.x += ImGui::GetIO().MouseDelta.x, s.pan.y += ImGui::GetIO().MouseDelta.y;
        else s.panning = false;
    }
    const ImVec2 size(uw * s.zoom, vh * s.zoom);
    const ImVec2 total(size.x * n + gap * (n - 1), size.y + labelH);
    const ImVec2 origin = originAt(s.zoom);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < n; ++i) {
        const Panel& pn = panels[static_cast<std::size_t>(i)];
        const ImVec2 at(origin.x + i * (size.x + gap), origin.y);
        checkerboard(dl, at, {at.x + size.x, at.y + size.y}, std::max(8.0f, s.zoom * 4.0f));
        const ImVec2 uvA(static_cast<float>(pn.u0) / s.imageW, static_cast<float>(pn.v0) / s.imageH);
        const ImVec2 uvB(static_cast<float>(pn.u0 + uw) / s.imageW, static_cast<float>(pn.v0 + vh) / s.imageH);
        if (r) r->imguiNearest(dl, true); // pixel art: nearest at any zoom, no mipmaps
        dl->AddImage(id, at, {at.x + size.x, at.y + size.y}, uvA, uvB);
        if (r) r->imguiNearest(dl, false);
        if (s.grid && s.zoom >= 6.0f) { // a line between texels
            for (int x = 1; x < uw; ++x) dl->AddLine({at.x + x * s.zoom, at.y}, {at.x + x * s.zoom, at.y + size.y}, IM_COL32(0, 0, 0, 50));
            for (int y = 1; y < vh; ++y) dl->AddLine({at.x, at.y + y * s.zoom}, {at.x + size.x, at.y + y * s.zoom}, IM_COL32(0, 0, 0, 50));
        }
        if (sheet && !s.clipView && s.cells) {
            for (int x = 0; x <= s.imageW; x += s.sheet.cellW) dl->AddLine({at.x + x * s.zoom, at.y}, {at.x + x * s.zoom, at.y + size.y}, IM_COL32(255, 200, 60, 140));
            for (int y = 0; y <= s.imageH; y += s.sheet.cellH) dl->AddLine({at.x, at.y + y * s.zoom}, {at.x + size.x, at.y + y * s.zoom}, IM_COL32(255, 200, 60, 140));
        }
        if (sheet && s.clipView) { // the pivot: where the sprite stands
            const ImVec2 p(at.x + (s.sheet.pivotX + 0.5f) * s.zoom, at.y + (s.sheet.pivotY + 0.5f) * s.zoom);
            const float k = std::max(6.0f, s.zoom * 1.5f);
            dl->AddLine({p.x - k, p.y}, {p.x + k, p.y}, IM_COL32(255, 60, 60, 220), 2.0f);
            dl->AddLine({p.x, p.y - k}, {p.x, p.y + k}, IM_COL32(255, 60, 60, 220), 2.0f);
        }
        dl->AddRect(at, {at.x + size.x, at.y + size.y}, IM_COL32(255, 255, 255, 60));
        if (labels) {
            const float w = ImGui::CalcTextSize(pn.label.c_str()).x;
            dl->AddText({at.x + (size.x - w) * 0.5f, at.y + size.y + labelH * 0.2f}, ImGui::GetColorU32(ImGuiCol_Text), pn.label.c_str());
        }
    }
    ImGui::SetCursorScreenPos(origin);
    ImGui::InvisibleButton("##image", ImVec2(std::max(total.x, 1.0f), std::max(total.y, 1.0f)));
    if (ImGui::IsItemHovered()) {
        const ImVec2 m = ImGui::GetMousePos();
        const int i = std::clamp(static_cast<int>((m.x - origin.x) / (size.x + gap)), 0, n - 1);
        const Panel& pn = panels[static_cast<std::size_t>(i)];
        const float lx = m.x - origin.x - i * (size.x + gap), ly = m.y - origin.y;
        if (lx < size.x && ly < size.y) {
            const int tx = pn.u0 + static_cast<int>(lx / s.zoom), ty = pn.v0 + static_cast<int>(ly / s.zoom);
            std::string tip = std::format("texel {}, {}", tx, ty);
            if (sheet && s.sheet.cellW > 0) tip += std::format("  cell {}, {} (column, row)", tx / s.sheet.cellW, ty / s.sheet.cellH);
            if (!pn.label.empty()) tip = pn.label + ": " + tip;
            ImGui::SetTooltip("%s", tip.c_str());
        }
    }
    ImGui::EndChild();
}

void view3D(Renderer* r, const Entry& e) {
    State& s = st();
    ImGui::Checkbox("Wireframe", &s.wire);
    ImGui::SameLine();
    ImGui::Checkbox("Turntable", &s.spin);
    ImGui::SameLine();
    if (ImGui::Button("Reset view")) s.yaw = 0.6f, s.pitch = -0.35f, s.distance = 0.0f;
    ImGui::SameLine();
    ImGui::TextDisabled("drag: orbit, wheel: zoom");
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    s.viewSize = {std::max(64.0f, avail.x), std::max(64.0f, avail.y)};
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##model", avail.x > 1 && avail.y > 1 ? avail : ImVec2(64, 64));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f)) {
        s.yaw -= ImGui::GetIO().MouseDelta.x * 0.01f;
        s.pitch = std::clamp(s.pitch - ImGui::GetIO().MouseDelta.y * 0.01f, -1.5f, 1.5f);
    }
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f) s.distance *= std::pow(0.88f, ImGui::GetIO().MouseWheel);
    if (s.spin) s.yaw += ImGui::GetIO().DeltaTime * 0.6f, editor::keepFramesComing();
    if (r && s.target && s.renders > 0)
        ImGui::GetWindowDrawList()->AddImage(static_cast<ImTextureID>(r->imguiTexture(s.target)), at,
                                             {at.x + static_cast<float>(s.targetSize.x), at.y + static_cast<float>(s.targetSize.y)}, {0, 1}, {1, 0});
    else ImGui::GetWindowDrawList()->AddText({at.x + 8, at.y + 8}, IM_COL32(160, 160, 160, 255), std::format("Cannot load {}", e.name).c_str());
}

nlohmann::json describeJson() {
    State& s = st();
    const Entry* e = pickedEntry();
    if (!e) return {{"assets", s.entries.size()}, {"picked", nullptr}};
    nlohmann::json j{{"name", e->name}, {"kind", kKindNames[static_cast<int>(e->kind)]}};
    if (e->kind == Kind::Model) {
        j["model"] = s.modelJson;
        j["view"] = {{"size", {s.viewSize.x, s.viewSize.y}}, {"yaw", s.yaw}, {"pitch", s.pitch}, {"distance", s.distance}, {"wire", s.wire}, {"spin", s.spin}, {"renders", s.renders}};
        if (s.drawn >= 0.0) j["covers"] = std::round(s.drawn * 1000.0) / 1000.0;
        return j;
    }
    j["size"] = {s.imageW, s.imageH};
    j["zoom"] = s.zoom;
    if (e->kind == Kind::Sheet && s.sheetOf == e->name) {
        nlohmann::json actions = nlohmann::json::object();
        for (const Action& a : s.sheet.actions) {
            nlohmann::json clips = nlohmann::json::object();
            for (const SheetClip& c : a.clips) clips[c.name] = {{"row", c.row}, {"frames", c.frames}};
            actions[a.name] = {{"fps", a.fps}, {"loop", a.loop}, {"clips", clips}};
        }
        j["sheet"] = {{"image", s.sheet.image}, {"cell", {s.sheet.cellW, s.sheet.cellH}}, {"pivot", {s.sheet.pivotX, s.sheet.pivotY}}, {"actions", actions}};
        if (s.clipView && !s.sheet.actions.empty()) {
            const Action& a = s.sheet.actions[static_cast<std::size_t>(s.action)];
            j["player"] = {{"action", a.name}, {"clip", s.allClips || a.clips.empty() ? "all" : a.clips[static_cast<std::size_t>(s.clip)].name},
                           {"frame", s.frame}, {"playing", s.playing}, {"speed", s.speed}, {"loop", s.loop}};
        }
    }
    return j;
}

std::string describe() {
    State& s = st();
    const Entry* e = pickedEntry();
    if (!e) return std::format("{} assets; none picked\n", s.entries.size());
    std::string out = std::format("{} ({})\n", e->name, kKindNames[static_cast<int>(e->kind)]);
    if (e->kind == Kind::Model) {
        out += s.modelInfo;
        out += std::format("view {:.0f} x {:.0f}, yaw {:.2f}, pitch {:.2f}, distance {:.2f}{}{}, renders {}\n", s.viewSize.x, s.viewSize.y, s.yaw, s.pitch,
                           s.distance, s.wire ? ", wireframe" : "", s.spin ? ", turntable" : "", s.renders);
        if (s.drawn >= 0.0) out += std::format("the model covers {:.1f}% of the view (the last probe)\n", s.drawn * 100.0);
        return out;
    }
    out += std::format("{} x {} px, zoom {:.2f}\n", s.imageW, s.imageH, s.zoom);
    if (e->kind == Kind::Sheet && s.sheetOf == e->name) {
        out += std::format("image {}, cells {} x {} ({} x {}), pivot {}, {}, {} actions\n", s.sheet.image, s.sheet.cellW, s.sheet.cellH,
                           s.sheet.cellW ? s.imageW / s.sheet.cellW : 0, s.sheet.cellH ? s.imageH / s.sheet.cellH : 0, s.sheet.pivotX, s.sheet.pivotY,
                           s.sheet.actions.size());
        if (s.clipView && !s.sheet.actions.empty()) {
            const Action& a = s.sheet.actions[static_cast<std::size_t>(s.action)];
            if (!a.clips.empty())
                out += std::format("clip view: {} / {}, frame {} of {}, {}, speed {:.2f}x, {}{}\n", a.name,
                                   s.allClips ? std::format("all {} directions", a.clips.size()) : a.clips[static_cast<std::size_t>(s.clip)].name, s.frame,
                                   a.clips[static_cast<std::size_t>(s.clip)].frames, s.playing ? "playing" : "paused", s.speed, s.loop ? "loops" : "one-shot",
                                   a.loop ? "" : " (the action is a one-shot)");
        }
    }
    return out;
}

} // namespace

void assetBrowserPanel(Scene* scene, Renderer* r) {
    State& s = st();
    if (!s.scanned) scan();
    if (ImGui::Button("Refresh")) scan();
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "filter", &s.filter);
    ImGui::RadioButton("All", &s.show, 0);
    ImGui::SameLine();
    ImGui::RadioButton("2D", &s.show, 1);
    ImGui::SameLine();
    ImGui::RadioButton("3D", &s.show, 2);
    ImGui::SameLine();
    ImGui::RadioButton("Anims", &s.show, 3);
    ImGui::Separator();
    ImGui::BeginChild("##assets");
    const float thumb = ImGui::GetFontSize() * 2.2f;
    for (const Entry& e : s.entries) {
        if ((s.show == 1 && e.kind == Kind::Model) || (s.show == 2 && e.kind != Kind::Model) || (s.show == 3 && !e.animated)) continue;
        if (!s.filter.empty() && e.name.find(s.filter) == std::string::npos) continue;
        ImGui::PushID(e.name.c_str());
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::Selectable("##row", e.name == s.picked, 0, ImVec2(0, thumb))) pick(e.name);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImVec2 box{at.x + thumb, at.y + thumb};
        if (e.kind == Kind::Model) {
            dl->AddRectFilled(at, box, IM_COL32(40, 60, 90, 255));
            dl->AddText({at.x + 4, at.y + thumb * 0.3f}, IM_COL32(200, 220, 255, 255), "3D");
        } else if (ImGui::IsItemVisible() && scene && r) { // thumbnails: the textures themselves (loaded once)
            checkerboard(dl, at, box, thumb / 4.0f);
            std::string image = e.name;
            if (e.kind == Kind::Sheet) {
                Sheet sh;
                if (e.name == s.sheetOf) image = s.sheet.image;
                else if (readSheet(e.name, sh)) image = sh.image;
            }
            if (const TextureHandle tex = scene->assets.texture(*r, image)) {
                r->imguiNearest(dl, true); // pixel art: nearest, shrunk too
                dl->AddImage(static_cast<ImTextureID>(r->imguiTexture(tex)), at, box);
                r->imguiNearest(dl, false);
            }
        }
        dl->AddText({box.x + 8, at.y + (thumb - ImGui::GetFontSize()) * 0.5f}, ImGui::GetColorU32(ImGuiCol_Text), e.name.c_str());
        ImGui::PopID();
    }
    ImGui::EndChild();
}

void assetViewPanel(Scene* scene, Renderer* r) {
    const Entry* e = pickedEntry();
    if (!e) return ImGui::TextDisabled("Pick an asset at the left.");
    if (e->kind == Kind::Model) view3D(r, *e);
    else view2D(scene, r, *e);
}

void assetInfoPanel() {
    const std::string text = describe();
    ImGui::TextWrapped("%s", text.c_str());
    const State& s = st();
    const Entry* e = pickedEntry();
    if (!e || e->kind != Kind::Sheet || s.sheetOf != e->name) return;
    ImGui::SeparatorText("Actions");
    for (const Action& a : s.sheet.actions) {
        if (!ImGui::TreeNode(a.name.c_str())) continue;
        ImGui::TextDisabled("%.0f fps%s", a.fps, a.loop ? ", loops" : "");
        for (const SheetClip& c : a.clips) ImGui::BulletText("%s: row %d, %d frames", c.name.c_str(), c.row, c.frames);
        ImGui::TreePop();
    }
}

void assetViewerRender(Scene& scene, Renderer& r) {
    State& s = st();
    const Entry* e = pickedEntry();
    if (!e || e->kind != Kind::Model) return;
    const ModelAsset* model = scene.assets.model(r, e->name);
    if (!model) return void(s.modelInfo = "does not load\n");
    // No texture on any part (a stray export whose .mtl is gone): the textured model of the same name,
    // when there is one (a Blockbench model in its own folder: guns/laser_rifle/laser_rifle.obj).
    std::string shownAs;
    const auto hasTexture = [](const ModelAsset& m) {
        for (TextureHandle t : m.textures)
            if (t) return true;
        return false;
    };
    if (!hasTexture(*model)) {
        const std::string stem = fs::path(e->name).stem().string();
        for (const Entry& other : s.entries) {
            if (other.kind != Kind::Model || other.name == e->name || fs::path(other.name).stem().string() != stem) continue;
            if (const ModelAsset* m = scene.assets.model(r, other.name); m && hasTexture(*m)) {
                model = m, shownAs = other.name;
                break;
            }
        }
    }
    const glm::ivec2 size(static_cast<int>(s.viewSize.x), static_cast<int>(s.viewSize.y));
    if (size != s.targetSize || !s.target) {
        if (s.target) r.destroyTexture(s.target);
        s.target = r.createSubViewport(size.x, size.y), s.targetSize = size;
    }
    const glm::vec3 lo = model->obj.boundsMin, hi = model->obj.boundsMax;
    const glm::vec3 centre = (lo + hi) * 0.5f;
    const float radius = std::max(glm::length(hi - lo) * 0.5f, 0.05f);
    if (s.distance <= 0.0f) s.distance = radius * 3.2f;
    Camera cam;
    cam.yaw = s.yaw, cam.pitch = s.pitch, cam.fovY = glm::radians(40.0f);
    cam.position = centre - cam.forward() * s.distance;
    cam.nearPlane = std::max(0.01f, s.distance - radius * 2.0f), cam.farPlane = s.distance + radius * 2.0f;
    std::size_t textured = 0;
    for (TextureHandle t : model->textures) textured += t != 0;
    s.modelInfo = std::format("{} parts ({} textured), {} objects, bounds {:.2f} x {:.2f} x {:.2f} m\n", model->meshes.size(), textured,
                              model->obj.objects.size(), hi.x - lo.x, hi.y - lo.y, hi.z - lo.z);
    if (!shownAs.empty()) s.modelInfo += std::format("untextured: showing the textured {}\n", shownAs);
    s.modelJson = {{"parts", model->meshes.size()}, {"textured", textured}, {"objects", model->obj.objects.size()},
                   {"bounds", {std::round((hi.x - lo.x) * 100.0) / 100.0, std::round((hi.y - lo.y) * 100.0) / 100.0, std::round((hi.z - lo.z) * 100.0) / 100.0}}};
    if (!shownAs.empty()) s.modelJson["shown_as"] = shownAs;
    if (!s.target || !r.beginSubViewport(s.target, {0.16f, 0.17f, 0.2f, 1.0f})) return;
    r.setCamera(cam);
    r.setFog({});
    r.setWireframe(s.wire);
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.world().drawMesh(model->meshes[i], model->textures[i], glm::mat4(1.0f), glm::vec4(1.0f));
    r.setWireframe(false);
    r.endSubViewport();
    ++s.renders;
    if (s.probe) { // a readback (slow): the pixels that are not the background
        s.probe = false;
        int w = 0, h = 0;
        std::vector<std::uint8_t> rgba;
        if (r.readTexture(s.target, w, h, rgba) && w * h > 0) {
            std::size_t n = 0;
            for (std::size_t i = 0; i + 3 < rgba.size(); i += 4)
                n += std::abs(rgba[i] - 41) + std::abs(rgba[i + 1] - 43) + std::abs(rgba[i + 2] - 51) > 12;
            s.drawn = static_cast<double>(n) / (static_cast<double>(w) * h);
        }
    }
}

void registerAssetViewerCommands() {
    console().addCommand("ed_asset", "ed_asset [name] [clip|sheet] [action=<a>] [all|one] [play|pause] [loop|once] [speed=<x>] [wire|solid] [spin] [probe] [--json]: pick an asset in the studio's Assets tab (2D, 3D and sheet animations), and describe the view",
                         [](const Console::Args& in, std::string& out) {
                             bool asJson = false;
                             const Console::Args a = Console::withoutFlag(in, "--json", asJson);
                             State& s = st();
                             if (!s.scanned) scan();
                             if (a.size() > 1) {
                                 pick(a[1]);
                                 if (!pickedEntry()) out += std::format("no asset '{}'\n", a[1]);
                             }
                             for (std::size_t i = 2; i < a.size(); ++i) {
                                 if (a[i] == "clip") s.clipView = 1;
                                 else if (a[i] == "sheet") s.clipView = 0;
                                 else if (a[i] == "wire") s.wire = true;
                                 else if (a[i] == "spin") s.spin = true;
                                 else if (a[i] == "solid") s.wire = false;
                                 else if (a[i] == "probe") s.probe = true;
                                 else if (a[i] == "all") s.clipView = 1, s.allClips = true;
                                 else if (a[i] == "one") s.allClips = false;
                                 else if (a[i] == "play") s.playing = true;
                                 else if (a[i] == "pause") s.playing = false;
                                 else if (a[i] == "loop") setLoop(true);
                                 else if (a[i] == "once") setLoop(false);
                                 else if (a[i].starts_with("speed=")) s.speed = std::clamp(std::strtof(a[i].c_str() + 6, nullptr), 0.1f, 4.0f);
                                 else if (a[i].starts_with("action=") && s.sheetOf == s.picked) {
                                     bool found = false;
                                     for (int k = 0; k < static_cast<int>(s.sheet.actions.size()); ++k)
                                         if (s.sheet.actions[static_cast<std::size_t>(k)].name == a[i].substr(7))
                                             found = true, s.clipView = 1, s.action = k, s.clip = s.frame = 0, s.playing = true;
                                     if (!found) out += std::format("no action '{}'\n", a[i].substr(7));
                                 }
                             }
                             out += asJson ? describeJson().dump(1) + "\n" : describe();
                         });
}

} // namespace dangine
