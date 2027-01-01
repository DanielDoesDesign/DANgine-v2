// The studio's Assets tab (asset_viewer.h).
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/asset_index.h>
#include <dangine/editor/asset_picker.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/model_preview.h>

#include <dangine/assets.h>
#include <dangine/audio.h>
#include <dangine/camera.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor.h>
#include <dangine/editor/frames.h>
#include <dangine/files.h>
#include <dangine/folder_dialog.h>
#include <dangine/image.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <imgui.h>
#include <imgui_stdlib.h>
#include <nlohmann/json.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace dangine {

namespace {

// The files come from the asset index (asset_index.h); the viewer keeps only what it shows.
using Kind = AssetKind;
using Entry = AssetEntry;
using Sheet = AssetSheet;
using Action = AssetSheet::Action;
using SheetClip = AssetSheet::Clip;
constexpr int kAssets = kAssetsRoot;

struct State {
    bool loaded = false; // its settings read
    std::string filter, picked;
    int show = 0; // 0 all, 1 2D, 2 3D, 3 animated sheets, 4 sounds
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
    ModelPreview model; // the picked model, orbited (model_preview.h)
};
State& st() {
    static State s;
    return s;
}

bool readSheet(const std::string& name, Sheet& out) { return readAssetSheet(name, out); }
TextureHandle textureOf(Renderer* r, const std::string& image) { return assetTexture(r, image); }

// The viewer's entry in editor_settings.json: loop (one setting for every sheet, not the action's own).
// The watched folders are the asset index's.
void loadSettings() {
    State& s = st();
    if (s.loaded) return;
    s.loaded = true;
    watchedAssetFolders(); // first: the index takes the folders this entry once held, before it is saved without them
    if (const nlohmann::json j = editorSettingsEntry("asset_viewer"); j.is_object()) s.loop = j.value("loop", true);
}

void saveSettings() {
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    setEditorSettingsEntry("asset_viewer", {{"loop", st().loop}});
}

void setLoop(bool on) {
    st().loop = on;
    saveSettings();
}

const Entry* pickedEntry() { return findAssetEntry(st().picked); }

void pick(const std::string& name) {
    State& s = st();
    loadSettings();
    s.picked = name;
    if (!pickedEntry()) s.picked = "assets/" + name; // a name under assets/ may leave the root out
    s.zoom = 0.0f, s.pan = {0.0f, 0.0f}, s.action = s.clip = s.frame = 0, s.clock = 0.0f, s.clipView = 0, s.playing = true;
    s.sheetOf.clear();
    s.imageW = s.imageH = 0;
    const Entry* e = pickedEntry();
    if (!e) return;
    if (e->kind == Kind::Sheet && readSheet(e->name, s.sheet)) {
        s.sheetOf = e->name, s.clipView = s.sheet.actions.empty() ? 0 : 1;
    }
    if (e->kind == Kind::Sound) return pickAudio(e->audio);
    const std::string image = e->kind == Kind::Sheet ? s.sheet.image : e->name;
    if (e->kind != Kind::Model) assetImageSize(image, s.imageW, s.imageH);
}

std::string imageOf(const Entry& e) { return e.kind == Kind::Sheet ? st().sheet.image : e.name; }

// The index listed again: read the picked asset again without moving the view.
void refreshPicked() {
    State& s = st();
    const Entry* e = pickedEntry();
    if (!e) return;
    if (e->kind == Kind::Sheet && readSheet(e->name, s.sheet)) s.sheetOf = e->name;
    if (e->kind != Kind::Model && e->kind != Kind::Sound) assetImageSize(imageOf(*e), s.imageW, s.imageH);
}

bool addFolder(const std::string& dir) {
    if (!addWatchedAssetFolder(dir)) return false;
    refreshPicked();
    return true;
}

void removeFolder(std::size_t i) {
    removeWatchedAssetFolder(i);
    refreshPicked();
}

// About once a second while the tab shows: a watched folder whose files changed is listed again.
void watchFolders() {
    if (pollWatchedAssetFolders()) refreshPicked();
}

void checkerboard(ImDrawList* dl, ImVec2 a, ImVec2 b, float cell) {
    dl->AddRectFilled(a, b, IM_COL32(52, 52, 56, 255));
    for (float y = a.y; y < b.y; y += cell)
        for (float x = a.x + (static_cast<int>((y - a.y) / cell) % 2) * cell; x < b.x; x += cell * 2.0f)
            dl->AddRectFilled({x, y}, {std::min(x + cell, b.x), std::min(y + cell, b.y)}, IM_COL32(70, 70, 76, 255));
}

// The 2D view: the whole image (cells, pixel grid) or one clip's frame, big, with the pivot.
void view2D(Renderer* r, const Entry& e) {
    State& s = st();
    const std::string image = imageOf(e);
    const TextureHandle tex = textureOf(r, image);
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

nlohmann::json describeJson() {
    State& s = st();
    const Entry* e = pickedEntry();
    if (!e) return {{"assets", assetEntries().size()}, {"picked", nullptr}};
    nlohmann::json j{{"name", e->name}, {"kind", assetKindName(e->kind)}};
    if (e->kind == Kind::Sound) {
        if (const AudioAsset* a = findAudioAsset(e->audio))
            j["sound"] = {{"audio", a->name}, {"format", a->format}, {"bytes", a->bytes}, {"length", a->length}, {"channels", a->channels}, {"rate", a->rate}};
        return j;
    }
    if (e->kind == Kind::Model) {
        const ModelPreview& m = s.model;
        j["model"] = m.json;
        j["view"] = {{"size", {m.viewSize.x, m.viewSize.y}}, {"yaw", m.yaw}, {"pitch", m.pitch}, {"distance", m.distance}, {"wire", m.wire}, {"spin", m.spin}, {"renders", m.renders}};
        if (m.drawn >= 0.0) j["covers"] = std::round(m.drawn * 1000.0) / 1000.0;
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
    if (!e) return std::format("{} assets; none picked\n", assetEntries().size());
    std::string out = std::format("{} ({})\n", e->name, assetKindName(e->kind));
    if (e->kind == Kind::Sound) {
        const AudioAsset* a = findAudioAsset(e->audio);
        if (!a) return out + "the audio service cannot find it\n";
        out += std::format("{}, {:.1f} KB", a->format, static_cast<double>(a->bytes) / 1024.0);
        if (a->length > 0.0f) out += std::format(", {:.2f} s", a->length);
        if (a->channels > 0) out += std::format(", {} ch, {} Hz", a->channels, a->rate);
        return out + "\n";
    }
    if (e->kind == Kind::Model) {
        const ModelPreview& m = s.model;
        out += m.info;
        out += std::format("view {:.0f} x {:.0f}, yaw {:.2f}, pitch {:.2f}, distance {:.2f}{}{}, renders {}\n", m.viewSize.x, m.viewSize.y, m.yaw, m.pitch,
                           m.distance, m.wire ? ", wireframe" : "", m.spin ? ", turntable" : "", m.renders);
        if (m.drawn >= 0.0) out += std::format("the model covers {:.1f}% of the view (the last probe)\n", m.drawn * 100.0);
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

// The header colour of a watched folder's section (from outside the game's own folders).
ImVec4 watchedColour() { return assetWatchedColour(); }

// One asset's row: its thumbnail and its path inside its section.
void assetRow(Renderer* r, const Entry& e, float thumb) {
    State& s = st();
    ImGui::PushID(e.name.c_str());
    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (ImGui::Selectable("##row", e.name == s.picked, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(0, thumb))) {
        pick(e.name);
        if (e.kind == Kind::Sound && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) playAudio(e.audio);
    }
    ImGui::SetItemTooltip("%s", e.name.c_str());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 box{at.x + thumb, at.y + thumb};
    if (e.kind == Kind::Model) {
        dl->AddRectFilled(at, box, IM_COL32(40, 60, 90, 255));
        dl->AddText({at.x + 4, at.y + thumb * 0.3f}, IM_COL32(200, 220, 255, 255), "3D");
    } else if (e.kind == Kind::Sound) {
        dl->AddRectFilled(at, box, IM_COL32(70, 50, 90, 255));
        dl->AddText({at.x + 4, at.y + thumb * 0.3f}, IM_COL32(230, 210, 255, 255), "snd");
    } else if (ImGui::IsItemVisible() && r) { // thumbnails: the textures themselves (loaded once)
        checkerboard(dl, at, box, thumb / 4.0f);
        std::string image = e.name;
        if (e.kind == Kind::Sheet) {
            Sheet sh;
            if (e.name == s.sheetOf) image = s.sheet.image;
            else if (readSheet(e.name, sh)) image = sh.image;
        }
        if (const TextureHandle tex = textureOf(r, image)) {
            r->imguiNearest(dl, true); // pixel art: nearest, shrunk too
            dl->AddImage(static_cast<ImTextureID>(r->imguiTexture(tex)), at, box);
            r->imguiNearest(dl, false);
        }
    }
    dl->AddText({box.x + 8, at.y + (thumb - ImGui::GetFontSize()) * 0.5f}, ImGui::GetColorU32(ImGuiCol_Text), e.label.c_str());
    if (e.kind == Kind::Sound)
        if (const AudioAsset* a = findAudioAsset(e.audio); a && a->length > 0.0f) {
            const std::string len = std::format("{:.1f}s", a->length);
            dl->AddText({ImGui::GetItemRectMax().x - ImGui::CalcTextSize(len.c_str()).x - 4, at.y + (thumb - ImGui::GetFontSize()) * 0.5f},
                        ImGui::GetColorU32(ImGuiCol_TextDisabled), len.c_str());
        }
    ImGui::PopID();
}

} // namespace

void assetBrowserPanel(Renderer* r) {
    State& s = st();
    loadSettings();
    const std::vector<std::string>& folders = watchedAssetFolders();
    if (const auto dir = takeChosenFolder()) addFolder(*dir);
    watchFolders();
    if (ImGui::Button("Refresh")) rescanAssets(), refreshPicked();
    ImGui::SameLine();
    if (ImGui::Button("Add folder...")) openFolderDialog(folders.empty() ? std::string() : folders.back());
    ImGui::SetItemTooltip("Watch a folder anywhere: its images, sheets and sounds get their own section, listed again when its files change");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##filter", "filter", &s.filter);
    ImGui::RadioButton("All", &s.show, 0);
    ImGui::SameLine();
    ImGui::RadioButton("2D", &s.show, 1);
    ImGui::SameLine();
    ImGui::RadioButton("3D", &s.show, 2);
    ImGui::SameLine();
    ImGui::RadioButton("Anims", &s.show, 3);
    ImGui::SameLine();
    ImGui::RadioButton("Audio", &s.show, 4);
    ImGui::Separator();
    ImGui::BeginChild("##assets");
    const float thumb = ImGui::GetFontSize() * 2.2f;
    const auto shown = [&](const Entry& e) {
        if ((s.show == 1 && (e.kind == Kind::Model || e.kind == Kind::Sound)) || (s.show == 2 && e.kind != Kind::Model) || (s.show == 3 && !e.animated) ||
            (s.show == 4 && e.kind != Kind::Sound))
            return false;
        return s.filter.empty() || e.label.find(s.filter) != std::string::npos || e.name.find(s.filter) != std::string::npos;
    };
    // A section per source, collapsible: each watched folder (in the order added), then assets/.
    std::vector<int> sections;
    for (int i = 0; i < static_cast<int>(folders.size()); ++i) sections.push_back(i);
    sections.push_back(kAssets);
    const std::vector<Entry>& entries = assetEntries();
    int removing = -1;
    for (const int sec : sections) {
        const bool watched = sec >= 0;
        int count = 0;
        for (const Entry& e : entries) count += e.root == sec && shown(e);
        const bool missing = watched && watchedAssetFolderMissing(static_cast<std::size_t>(sec));
        const std::string title = watched ? assetFolderLabel(folders[static_cast<std::size_t>(sec)]) : "assets";
        const std::string head = std::format("{} ({}{})###sec{}", title, count, missing ? ", missing" : "", sec);
        if (watched) {
            const ImVec4 c = watchedColour();
            ImGui::PushStyleColor(ImGuiCol_Text, c);
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(c.x, c.y, c.z, 0.22f));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(c.x, c.y, c.z, 0.34f));
            ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(c.x, c.y, c.z, 0.46f));
        }
        const bool open = ImGui::CollapsingHeader(head.c_str(), ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
        if (watched) ImGui::PopStyleColor(4);
        ImGui::SetItemTooltip("%s", watched ? folders[static_cast<std::size_t>(sec)].c_str() : assetFilePath(title).c_str());
        if (watched) {
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
            ImGui::PushID(sec);
            if (ImGui::SmallButton("x")) removing = sec;
            ImGui::SetItemTooltip("Stop watching this folder");
            ImGui::PopID();
        }
        if (!open) continue;
        for (const Entry& e : entries)
            if (e.root == sec && shown(e)) assetRow(r, e, thumb);
    }
    ImGui::EndChild();
    if (removing >= 0) removeFolder(static_cast<std::size_t>(removing));
}

void assetViewPanel(Renderer* r) {
    const Entry* e = pickedEntry();
    if (!e) return ImGui::TextDisabled("Pick an asset at the left.");
    if (e->kind == Kind::Sound) audioPlayerPanel(false);
    else if (e->kind == Kind::Model) st().model.view(r);
    else view2D(r, *e);
}

void assetViewerRender(Renderer& r) {
    State& s = st();
    const Entry* e = pickedEntry();
    s.model.show(e && e->kind == Kind::Model ? e->name : std::string());
    s.model.render(r);
}

void registerAssetViewerCommands() {
    console().addCommand("ed_asset_folder", "ed_asset_folder [add <path> | remove <path or number>]: the Assets tab's watched folders (their images and sheets listed first, again when they change); lists them",
                         [](const Console::Args& a, std::string& out) {
                             const std::vector<std::string>& folders = watchedAssetFolders();
                             if (a.size() > 2 && a[1] == "add") {
                                 if (!addFolder(a[2])) out += std::format("not added: {} (not a folder, or watched already)\n", a[2]);
                             } else if (a.size() > 2 && a[1] == "remove") {
                                 std::string dir = a[2];
                                 std::replace(dir.begin(), dir.end(), '\\', '/');
                                 auto it = std::find(folders.begin(), folders.end(), dir);
                                 char* end = nullptr;
                                 const long n = std::strtol(a[2].c_str(), &end, 10);
                                 if (it == folders.end() && end && *end == 0 && n >= 0 && n < static_cast<long>(folders.size())) it = folders.begin() + n;
                                 if (it == folders.end()) out += std::format("not watched: {}\n", a[2]);
                                 else removeFolder(static_cast<std::size_t>(it - folders.begin()));
                             } else if (a.size() > 1) out += "ed_asset_folder [add <path> | remove <path or number>]\n";
                             for (std::size_t i = 0; i < folders.size(); ++i) {
                                 int n = 0;
                                 for (const Entry& e : assetEntries()) n += e.root == static_cast<int>(i);
                                 out += std::format("{}: {} ({} assets{})\n", i, folders[i], n, watchedAssetFolderMissing(i) ? ", missing" : "");
                             }
                             if (folders.empty()) out += "no watched folders\n";
                         });
    console().addCommand("ed_asset", "ed_asset [name] [clip|sheet] [action=<a>] [all|one] [play|pause] [loop|once] [speed=<x>] [wire|solid] [spin] [probe] [--json]: pick an asset in the studio's Assets tab (2D, 3D and sheet animations), and describe the view",
                         [](const Console::Args& in, std::string& out) {
                             bool asJson = false;
                             const Console::Args a = Console::withoutFlag(in, "--json", asJson);
                             State& s = st();
                             loadSettings();
                             if (a.size() > 1) {
                                 pick(a[1]);
                                 if (!pickedEntry()) out += std::format("no asset '{}'\n", a[1]);
                             }
                             for (std::size_t i = 2; i < a.size(); ++i) {
                                 if (a[i] == "clip") s.clipView = 1;
                                 else if (a[i] == "sheet") s.clipView = 0;
                                 else if (a[i] == "wire") s.model.wire = true;
                                 else if (a[i] == "spin") s.model.spin = true;
                                 else if (a[i] == "solid") s.model.wire = false;
                                 else if (a[i] == "probe") s.model.probe = true;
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
