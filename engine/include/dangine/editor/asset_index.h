#pragma once
// The editor's index of the project's asset files: everything under the executable's assets/ folder plus
// the watched folders (anywhere on disk, kept in editor_settings.json). The studio's Assets tab lists it,
// the resource picker picks from it. It reads files itself (no level's asset cache), so it works with
// nothing running.
//
//   for (const AssetEntry& e : assetEntries()) if (e.kind == AssetKind::Sheet) ...;
//   TextureHandle t = assetTexture(renderer, "assets/sprites/male.png");
#include <dangine/renderer.h>

#include <cstdint>
#include <string>
#include <vector>

namespace dangine {

enum class AssetKind { Image, Sheet, Model, Sound };
const char* assetKindName(AssetKind kind); // "image", "sheet", "model", "sound"

// The section of assets/ (AssetEntry::root); a watched folder's section is its index (0, 1, ...).
inline constexpr int kAssetsRoot = -1;

struct AssetEntry {
    std::string name;      // from the executable's folder ("assets/..."), or absolute in a watched folder; '/' separated
    AssetKind kind = AssetKind::Image;
    bool animated = false; // a sheet with actions
    int root = kAssetsRoot; // its section: kAssetsRoot, or the watched folder it is in (watchedAssetFolders)
    std::string label;     // as listed: its path inside its section
    std::string audio;     // a sound: its name in the audio service (assets/: under it; elsewhere its path, addAudioFile)
};

// A sprite sheet's JSON as the editor reads it (dangine_sprites8's format: image, cell, pivot,
// pixelsPerMetre, actions -> fps, loop, clips -> direction -> row, frames).
struct AssetSheet {
    struct Clip {
        std::string name;
        int row = 0, frames = 1;
    };
    struct Action {
        std::string name;
        float fps = 8.0f; // 0 in the file (driven by the game: aim) reads as 8
        bool loop = true;
        std::vector<Clip> clips;
    };
    std::string image; // beside the JSON: from the executable's folder, or absolute
    int cellW = 0, cellH = 0, pivotX = 0, pivotY = 0;
    float pixelsPerMetre = 0.0f;
    std::vector<Action> actions;
};
// Reads the sheet `name` (an AssetEntry::name). False when it is not a sheet.
bool readAssetSheet(const std::string& name, AssetSheet& out);

// Every asset, watched folders first (in the order added), then assets/, each section by label. Scanned
// on first use.
const std::vector<AssetEntry>& assetEntries();
const AssetEntry* findAssetEntry(const std::string& name); // null: not indexed
// Lists every file again (the entries change: pointers into them go stale).
void rescanAssets();

// The watched folders: absolute, '/' separated.
const std::vector<std::string>& watchedAssetFolders();
bool watchedAssetFolderMissing(std::size_t i); // it was not there at the last scan
std::string assetFolderLabel(const std::string& dir); // the folder's own name
// False when it is not a folder, or watched already. Both rescan and save the list.
bool addWatchedAssetFolder(std::string dir);
void removeWatchedAssetFolder(std::size_t i);
// About once a second: a watched folder whose files changed is listed again. True when it rescanned.
bool pollWatchedAssetFolders();

// The file of an entry name (the executable's folder joined to a relative name).
std::string assetFilePath(const std::string& name);
// A PNG's size from its header, without decoding it.
bool assetImageSize(const std::string& name, int& w, int& h);
// The image's texture, read from its file and kept; read again when the file changed (looked at when a
// watched folder changed, and once a second while it is asked for). 0 when it does not load.
TextureHandle assetTexture(Renderer* r, const std::string& image);

} // namespace dangine
