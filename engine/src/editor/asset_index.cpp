// The editor's index of asset files (asset_index.h).
#include <dangine/editor/asset_index.h>

#include <dangine/audio.h>
#include <dangine/cvar.h>
#include <dangine/editor/editor.h>
#include <dangine/files.h>
#include <dangine/image.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>

namespace fs = std::filesystem;

namespace dangine {

namespace {

// An image read from its file, reloaded when the file changes.
struct OwnTexture {
    TextureHandle tex = 0;
    fs::file_time_type stamp{};
    std::uint64_t checked = 0; // the watch generation it was last compared at
    double checkedAt = -1.0;   // the clock at that look
};

struct Index {
    std::vector<AssetEntry> entries;
    bool scanned = false, loaded = false;
    std::vector<std::string> folders;      // watched, absolute, '/' separated
    std::vector<std::uint64_t> folderSigs; // each folder's signature at the last scan (0: missing)
    double nextWatch = 0.0;                // the clock of the next look at the folders
    std::uint64_t watchGen = 1;            // bumped when a watched folder changed
    std::map<std::string, OwnTexture> textures;
};
Index& ix() {
    static Index i;
    return i;
}

double seconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

fs::path baseDir() { return fs::path(executableDir()); }
constexpr const char* kRoot = "assets";
constexpr const char* kSettingsKey = "asset_folders";

void saveFolders() {
    if (const CVar* sc = cvars().find("script_active"); sc && sc->asBool()) return; // scenarios leave the file alone
    setEditorSettingsEntry(kSettingsKey, ix().folders);
}

// The watched folders from editor_settings.json, once: "asset_folders", or (kept there before the index
// had its own entry) the Assets tab's "asset_viewer" folders, moved over.
void loadFolders() {
    Index& x = ix();
    if (x.loaded) return;
    x.loaded = true;
    const auto take = [&](const nlohmann::json& list) {
        if (!list.is_array()) return false;
        for (const auto& d : list)
            if (d.is_string()) x.folders.push_back(d.get<std::string>());
        return true;
    };
    if (take(editorSettingsEntry(kSettingsKey))) return;
    if (const nlohmann::json old = editorSettingsEntry("asset_viewer"); old.is_object() && old.contains("folders") && take(old["folders"]))
        saveFolders();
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

bool isSoundExt(const std::string& ext) { return ext == ".wav" || ext == ".mp3" || ext == ".ogg" || ext == ".flac"; }

std::string lowerExt(const fs::path& p) {
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

// A sound file's entry: under assets/ the audio service's own name for it, elsewhere registered by its path.
void addSound(std::vector<AssetEntry>& out, const fs::path& file, const std::string& name, int section, const std::string& label) {
    const AudioAsset* a = section == kAssetsRoot ? findAudioAsset(label) : nullptr;
    if (!a) a = addAudioFile(fs::absolute(file).generic_string());
    if (a) out.push_back({name, AssetKind::Sound, false, section, label, a->name});
}

// One file's entry, when it is an asset. Models load only from the executable's folder (AssetCache).
void addFile(std::vector<AssetEntry>& out, const fs::path& file, const std::string& name, int section, const std::string& label) {
    const std::string ext = lowerExt(file);
    if (ext == ".png") out.push_back({name, AssetKind::Image, false, section, label});
    else if ((ext == ".obj" || ext == ".vox") && section == kAssetsRoot) out.push_back({name, AssetKind::Model, false, section, label});
    else if (isSoundExt(ext)) addSound(out, file, name, section, label);
    else if (ext == ".json") {
        AssetSheet sh;
        if (readAssetSheet(name, sh)) out.push_back({name, AssetKind::Sheet, !sh.actions.empty(), section, label});
    }
}

void scan() {
    loadFolders();
    Index& x = ix();
    x.entries.clear();
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(baseDir() / kRoot, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        if (!it->is_regular_file(ec)) continue;
        addFile(x.entries, it->path(), fs::relative(it->path(), baseDir(), ec).generic_string(), kAssetsRoot,
                fs::relative(it->path(), baseDir() / kRoot, ec).generic_string());
    }
    x.folderSigs.assign(x.folders.size(), 0);
    for (int f = 0; f < static_cast<int>(x.folders.size()); ++f) {
        const std::string& dir = x.folders[static_cast<std::size_t>(f)];
        x.folderSigs[static_cast<std::size_t>(f)] = folderSignature(dir);
        for (auto it = fs::recursive_directory_iterator(dir, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (!it->is_regular_file(ec)) continue;
            addFile(x.entries, it->path(), it->path().generic_string(), f, fs::relative(it->path(), dir, ec).generic_string());
        }
        ec.clear();
    }
    std::sort(x.entries.begin(), x.entries.end(), [](const AssetEntry& a, const AssetEntry& b) { return a.root != b.root ? a.root > b.root : a.label < b.label; });
    x.scanned = true;
}

} // namespace

const char* assetKindName(AssetKind kind) {
    static const char* kNames[] = {"image", "sheet", "model", "sound"};
    return kNames[static_cast<int>(kind)];
}

bool readAssetSheet(const std::string& name, AssetSheet& out) {
    std::ifstream in(assetFilePath(name));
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
            AssetSheet::Action act{an, a.value("fps", 0.0f), a.value("loop", true), {}};
            if (act.fps <= 0.0f) act.fps = 8.0f; // 0 in the file: driven by the game (aim); shown at 8
            if (const auto clips = a.find("clips"); clips != a.end() && clips->is_object())
                for (const auto& [cn, c] : clips->items()) act.clips.push_back({cn, c.value("row", 0), std::max(1, c.value("frames", 1))});
            out.actions.push_back(std::move(act));
        }
    }
    return out.cellW > 0 && out.cellH > 0;
}

const std::vector<AssetEntry>& assetEntries() {
    if (!ix().scanned) scan();
    return ix().entries;
}

const AssetEntry* findAssetEntry(const std::string& name) {
    for (const AssetEntry& e : assetEntries())
        if (e.name == name) return &e;
    return nullptr;
}

void rescanAssets() {
    ++ix().watchGen;
    scan();
}

const std::vector<std::string>& watchedAssetFolders() {
    loadFolders();
    return ix().folders;
}

bool watchedAssetFolderMissing(std::size_t i) { return i < ix().folderSigs.size() && ix().folderSigs[i] == 0; }

std::string assetFolderLabel(const std::string& dir) {
    const fs::path p(dir);
    const std::string leaf = p.filename().string();
    return leaf.empty() ? p.parent_path().filename().string() : leaf;
}

bool addWatchedAssetFolder(std::string dir) {
    loadFolders();
    std::replace(dir.begin(), dir.end(), '\\', '/');
    while (dir.size() > 3 && dir.back() == '/') dir.pop_back();
    Index& x = ix();
    std::error_code ec;
    if (dir.empty() || !fs::is_directory(dir, ec) || std::find(x.folders.begin(), x.folders.end(), dir) != x.folders.end()) return false;
    x.folders.push_back(dir);
    saveFolders();
    rescanAssets();
    return true;
}

void removeWatchedAssetFolder(std::size_t i) {
    Index& x = ix();
    if (i >= x.folders.size()) return;
    x.folders.erase(x.folders.begin() + static_cast<std::ptrdiff_t>(i));
    saveFolders();
    rescanAssets();
}

bool pollWatchedAssetFolders() {
    Index& x = ix();
    if (!x.scanned) scan();
    const double now = seconds();
    if (now < x.nextWatch) return false;
    x.nextWatch = now + 1.0;
    for (std::size_t i = 0; i < x.folders.size(); ++i)
        if (i >= x.folderSigs.size() || folderSignature(x.folders[i]) != x.folderSigs[i]) {
            rescanAssets();
            return true;
        }
    return false;
}

std::string assetFilePath(const std::string& name) {
    const fs::path p(name);
    return (p.is_absolute() ? p : baseDir() / p).generic_string();
}

bool assetImageSize(const std::string& name, int& w, int& h) {
    std::ifstream in(assetFilePath(name), std::ios::binary);
    unsigned char b[24];
    if (!in.read(reinterpret_cast<char*>(b), 24) || b[1] != 'P' || b[2] != 'N' || b[3] != 'G') return false;
    w = b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
    h = b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
    return true;
}

TextureHandle assetTexture(Renderer* r, const std::string& image) {
    if (!r) return 0;
    Index& x = ix();
    OwnTexture& t = x.textures[image];
    const double now = seconds();
    if (t.checked == x.watchGen && now - t.checkedAt < 1.0) return t.tex;
    t.checked = x.watchGen, t.checkedAt = now;
    const fs::path file = assetFilePath(image);
    std::error_code ec;
    const fs::file_time_type stamp = fs::last_write_time(file, ec);
    if (t.tex && !ec && stamp == t.stamp) return t.tex;
    if (t.tex) r->destroyTexture(t.tex), t.tex = 0;
    t.stamp = stamp;
    std::ifstream in(file, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (!bytes.empty()) t.tex = uploadImage(*r, decodeImage(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size()), image);
    return t.tex;
}

} // namespace dangine
