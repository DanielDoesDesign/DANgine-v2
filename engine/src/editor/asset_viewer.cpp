// The studio's Assets tab (asset_viewer.h).
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/audio_player.h>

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

enum class Kind { Image, Sheet, Model, Sound };
const char* kKindNames[] = {"image", "sheet", "model", "sound"};

// The browser's sections: the executable's assets/ and assets_dev/, then each watched folder (0, 1, ...).
constexpr int kAssets = -1, kAssetsDev = -2;

struct Entry {
    std::string name; // from the executable's folder (assets/... or assets_dev/...), or absolute in a watched folder; '/' separated
    Kind kind = Kind::Image;
    bool animated = false; // a sheet with actions
    int root = kAssets;    // its section: kAssets, kAssetsDev, or the watched folder it is in (State::folders)
    std::string label;     // as listed: its path inside its section
    std::string audio;     // a sound: its name in the audio service (assets/: under it; elsewhere its path, addAudioFile)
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

// A watched folder's image, loaded by the viewer (the asset cache reads only from the executable's
// folder), reloaded when its file changes.
struct OwnTexture {
    TextureHandle tex = 0;
    fs::file_time_type stamp{};
    std::uint64_t checked = 0; // the watch generation it was last compared at
};

struct State {
    std::vector<Entry> entries;
    bool scanned = false;
    // Watched folders: absolute, '/' separated, kept in editor_settings.json (asset_viewer.folders).
    std::vector<std::string> folders;
    std::vector<std::uint64_t> folderSigs; // each folder's last signature (its files' names, sizes, times)
    double nextWatch = 0.0;                // ImGui time of the next look
    std::uint64_t watchGen = 1;            // bumped when a watched folder changed
    std::map<std::string, OwnTexture> own;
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

// The viewer's entry in editor_settings.json: loop (one setting for every sheet, not the action's own) and the
// watched folders.
void saveSettings() {
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    setEditorSettingsEntry("asset_viewer", {{"loop", st().loop}, {"folders", st().folders}});
}

void setLoop(bool on) {
    st().loop = on;
    saveSettings();
}

std::string folderLabel(const std::string& dir) {
    const fs::path p(dir);
    const std::string leaf = p.filename().string();
    return leaf.empty() ? p.parent_path().filename().string() : leaf;
}

// A folder's files (names, sizes, times) hashed: a change in it changes the signature. 0: missing.
std::uint64_t folderSignature(const std::string& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) return 0;
    std::uint64_t h = 1469598103934665603ull;
    const auto mix = [&](std::uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        mix(std::hash<std::string>{}(it->path().generic_string()));
        mix(static_cast<std::uint64_t>(it->file_size(ec)));
        mix(static_cast<std::uint64_t>(it->last_write_time(ec).time_since_epoch().count()));
    }
    return h;
}

// An image's texture: under assets/ from the shared cache, in a watched folder (absolute) the viewer's own,
// reloaded when its file has changed since a watched folder last changed.
TextureHandle textureOf(Scene* scene, Renderer* r, const std::string& image) {
    if (!scene || !r) return 0;
    if (!fs::path(image).is_absolute()) return scene->assets.texture(*r, image);
    State& s = st();
    OwnTexture& t = s.own[image];
    if (t.checked == s.watchGen) return t.tex;
    t.checked = s.watchGen;
    std::error_code ec;
    const fs::file_time_type stamp = fs::last_write_time(image, ec);
    if (t.tex && !ec && stamp == t.stamp) return t.tex;
    if (t.tex) r->destroyTexture(t.tex), t.tex = 0;
    t.stamp = stamp;
    std::ifstream in(image, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!bytes.empty()) t.tex = uploadImage(*r, decodeImage(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()), image);
    return t.tex;
}

bool isSoundExt(const std::string& ext) { return ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac"; }

// A sound file's entry: under assets/ the audio service's own name for it, elsewhere registered by its path.
void addSound(std::vector<Entry>& out, const fs::path& file, const std::string& name, int section, const std::string& label) {
    const AudioAsset* a = section == kAssets ? findAudioAsset(label) : nullptr;
    if (!a) a = addAudioFile(fs::absolute(file).generic_string());
    if (a) out.push_back({name, Kind::Sound, false, section, label, a->name});
}

void scan() {
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        if (const nlohmann::json j = editorSettingsEntry("asset_viewer"); j.is_object()) {
            st().loop = j.value("loop", true);
            if (const auto f = j.find("folders"); f != j.end() && f->is_array())
                for (const auto& d : *f)
                    if (d.is_string()) st().folders.push_back(d.get<std::string>());
        }
    }
    State& s = st();
    s.entries.clear();
    for (const char* root : kRoots) {
    const int section = std::string_view(root) == "assets" ? kAssets : kAssetsDev;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(baseDir() / root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        std::string ext = it->path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        const std::string name = fs::relative(it->path(), baseDir(), ec).generic_string();
        const std::string inside = fs::relative(it->path(), baseDir() / root, ec).generic_string();
        if (ext == ".png") s.entries.push_back({name, Kind::Image, false, section, inside});
        else if (ext == ".obj" || ext == ".vox") s.entries.push_back({name, Kind::Model, false, section, inside});
        else if (isSoundExt(ext)) addSound(s.entries, it->path(), name, section, inside);
        else if (ext == ".json") {
            Sheet sh;
            if (readSheet(name, sh)) s.entries.push_back({name, Kind::Sheet, !sh.actions.empty(), section, inside});
        }
    }
    }
    // The watched folders: images, sheets and sounds (models load only from the executable's folder).
    s.folderSigs.assign(s.folders.size(), 0);
    for (int f = 0; f < static_cast<int>(s.folders.size()); ++f) {
        const std::string& dir = s.folders[static_cast<std::size_t>(f)];
        s.folderSigs[static_cast<std::size_t>(f)] = folderSignature(dir);
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            std::string ext = it->path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            const std::string name = it->path().generic_string();
            const std::string shown = fs::relative(it->path(), dir, ec).generic_string();
            if (ext == ".png") s.entries.push_back({name, Kind::Image, false, f, shown});
            else if (isSoundExt(ext)) addSound(s.entries, it->path(), name, f, shown);
            else if (ext == ".json") {
                Sheet sh;
                if (readSheet(name, sh)) s.entries.push_back({name, Kind::Sheet, !sh.actions.empty(), f, shown});
            }
        }
    }
    std::sort(s.entries.begin(), s.entries.end(), [](const Entry& a, const Entry& b) { return a.root != b.root ? a.root > b.root : a.label < b.label; });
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
    if (e->kind == Kind::Sound) return pickAudio(e->audio);
    const std::string image = e->kind == Kind::Sheet ? s.sheet.image : e->name;
    if (e->kind != Kind::Model) pngSize(baseDir() / image, s.imageW, s.imageH);
}

std::string imageOf(const Entry& e) { return e.kind == Kind::Sheet ? st().sheet.image : e.name; }

// A watched folder changed: list again, and read the picked asset again without moving the view.
void rescanKeepingView() {
    State& s = st();
    ++s.watchGen;
    scan();
    const Entry* e = pickedEntry();
    if (!e) return;
    if (e->kind == Kind::Sheet && readSheet(e->name, s.sheet)) s.sheetOf = e->name;
    if (e->kind != Kind::Model && e->kind != Kind::Sound) pngSize(baseDir() / imageOf(*e), s.imageW, s.imageH);
}

bool addFolder(std::string dir) {
    std::replace(dir.begin(), dir.end(), '\\', '/');
    while (dir.size() > 3 && dir.back() == '/') dir.pop_back();
    State& s = st();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec) || std::find(s.folders.begin(), s.folders.end(), dir) != s.folders.end()) return false;
    s.folders.push_back(dir);
    saveSettings();
    rescanKeepingView();
    return true;
}

void removeFolder(std::size_t i) {
    State& s = st();
    if (i >= s.folders.size()) return;
    s.folders.erase(s.folders.begin() + static_cast<std::ptrdiff_t>(i));
    saveSettings();
    rescanKeepingView();
}

// About once a second while the tab shows: a watched folder whose files changed is listed again.
void watchFolders() {
    State& s = st();
    const double now = ImGui::GetTime();
    if (now < s.nextWatch) return;
    s.nextWatch = now + 1.0;
    for (std::size_t i = 0; i < s.folders.size(); ++i)
        if (i >= s.folderSigs.size() || folderSignature(s.folders[i]) != s.folderSigs[i]) return rescanKeepingView();
}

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
    const TextureHandle tex = textureOf(scene, r, image);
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
    if (e->kind == Kind::Sound) {
        if (const AudioAsset* a = findAudioAsset(e->audio))
            j["sound"] = {{"audio", a->name}, {"format", a->format}, {"bytes", a->bytes}, {"length", a->length}, {"channels", a->channels}, {"rate", a->rate}};
        return j;
    }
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
    if (e->kind == Kind::Sound) {
        const AudioAsset* a = findAudioAsset(e->audio);
        if (!a) return out + "the audio service cannot find it\n";
        out += std::format("{}, {:.1f} KB", a->format, static_cast<double>(a->bytes) / 1024.0);
        if (a->length > 0.0f) out += std::format(", {:.2f} s", a->length);
        if (a->channels > 0) out += std::format(", {} ch, {} Hz", a->channels, a->rate);
        return out + "\n";
    }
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

// The header colour of a watched folder's section (from outside the game's own folders).
ImVec4 watchedColour() { return editorTheme() == 1 ? ImVec4(0.0f, 0.45f, 0.52f, 1.0f) : ImVec4(0.35f, 0.82f, 0.88f, 1.0f); }

// One asset's row: its thumbnail and its path inside its section.
void assetRow(Scene* scene, Renderer* r, const Entry& e, float thumb) {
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
    } else if (ImGui::IsItemVisible() && scene && r) { // thumbnails: the textures themselves (loaded once)
        checkerboard(dl, at, box, thumb / 4.0f);
        std::string image = e.name;
        if (e.kind == Kind::Sheet) {
            Sheet sh;
            if (e.name == s.sheetOf) image = s.sheet.image;
            else if (readSheet(e.name, sh)) image = sh.image;
        }
        if (const TextureHandle tex = textureOf(scene, r, image)) {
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

void assetBrowserPanel(Scene* scene, Renderer* r) {
    State& s = st();
    if (!s.scanned) scan();
    if (const auto dir = takeChosenFolder()) addFolder(*dir);
    watchFolders();
    if (ImGui::Button("Refresh")) rescanKeepingView();
    ImGui::SameLine();
    if (ImGui::Button("Add folder...")) openFolderDialog(s.folders.empty() ? std::string() : s.folders.back());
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
    // A section per source, collapsible: each watched folder (in the order added), then assets/ and assets_dev/.
    std::vector<int> sections;
    for (int i = 0; i < static_cast<int>(s.folders.size()); ++i) sections.push_back(i);
    sections.push_back(kAssets), sections.push_back(kAssetsDev);
    int removing = -1;
    for (const int sec : sections) {
        const bool watched = sec >= 0;
        int count = 0;
        for (const Entry& e : s.entries) count += e.root == sec && shown(e);
        const bool missing = watched && static_cast<std::size_t>(sec) < s.folderSigs.size() && s.folderSigs[static_cast<std::size_t>(sec)] == 0;
        const std::string title = watched ? folderLabel(s.folders[static_cast<std::size_t>(sec)]) : sec == kAssets ? "assets" : "assets_dev";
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
        ImGui::SetItemTooltip("%s", watched ? s.folders[static_cast<std::size_t>(sec)].c_str() : (baseDir() / title).generic_string().c_str());
        if (watched) {
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
            ImGui::PushID(sec);
            if (ImGui::SmallButton("x")) removing = sec;
            ImGui::SetItemTooltip("Stop watching this folder");
            ImGui::PopID();
        }
        if (!open) continue;
        for (const Entry& e : s.entries)
            if (e.root == sec && shown(e)) assetRow(scene, r, e, thumb);
    }
    ImGui::EndChild();
    if (removing >= 0) removeFolder(static_cast<std::size_t>(removing));
}

void assetViewPanel(Scene* scene, Renderer* r) {
    const Entry* e = pickedEntry();
    if (!e) return ImGui::TextDisabled("Pick an asset at the left.");
    if (e->kind == Kind::Sound) audioPlayerPanel(false);
    else if (e->kind == Kind::Model) view3D(r, *e);
    else view2D(scene, r, *e);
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
    console().addCommand("ed_asset_folder", "ed_asset_folder [add <path> | remove <path or number>]: the Assets tab's watched folders (their images and sheets listed first, again when they change); lists them",
                         [](const Console::Args& a, std::string& out) {
                             State& s = st();
                             if (!s.scanned) scan();
                             if (a.size() > 2 && a[1] == "add") {
                                 if (!addFolder(a[2])) out += std::format("not added: {} (not a folder, or watched already)\n", a[2]);
                             } else if (a.size() > 2 && a[1] == "remove") {
                                 std::string dir = a[2];
                                 std::replace(dir.begin(), dir.end(), '\\', '/');
                                 auto it = std::find(s.folders.begin(), s.folders.end(), dir);
                                 char* end = nullptr;
                                 const long n = std::strtol(a[2].c_str(), &end, 10);
                                 if (it == s.folders.end() && end && *end == 0 && n >= 0 && n < static_cast<long>(s.folders.size())) it = s.folders.begin() + n;
                                 if (it == s.folders.end()) out += std::format("not watched: {}\n", a[2]);
                                 else removeFolder(static_cast<std::size_t>(it - s.folders.begin()));
                             } else if (a.size() > 1) out += "ed_asset_folder [add <path> | remove <path or number>]\n";
                             for (std::size_t i = 0; i < s.folders.size(); ++i) {
                                 int n = 0;
                                 for (const Entry& e : s.entries) n += e.root == static_cast<int>(i);
                                 out += std::format("{}: {} ({} assets{})\n", i, s.folders[i], n, i < s.folderSigs.size() && s.folderSigs[i] == 0 ? ", missing" : "");
                             }
                             if (s.folders.empty()) out += "no watched folders\n";
                         });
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
