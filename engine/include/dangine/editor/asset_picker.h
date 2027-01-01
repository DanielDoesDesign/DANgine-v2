#pragma once
// The resource picker (engine core): a field that holds an asset's path, and the modal it opens to pick
// one from the asset index (asset_index.h: assets/ and the watched folders, the same as the Assets tab).
// The modal covers 80% of the window (it follows a resize), lists only the kinds the field takes, as a
// list or a grid of thumbnails, with a preview at the right that can be hidden.
//
//   if (assetField("visuals.legs_sheet", row.legsSheet, kAssetSheets)) changed();
//
// A file from a watched folder is stored by its absolute path: it works on this machine only (the
// field shows it in the watched colour and says so).
#include <dangine/editor/asset_index.h>

#include <imgui.h>

#include <string>
#include <string_view>

namespace dangine {

class Renderer;

// Which kinds a field takes: a mask of AssetKind bits.
using AssetKinds = unsigned;
constexpr AssetKinds assetKindBit(AssetKind k) { return 1u << static_cast<unsigned>(k); }
inline constexpr AssetKinds kAssetImages = assetKindBit(AssetKind::Image);
inline constexpr AssetKinds kAssetSheets = assetKindBit(AssetKind::Sheet);
inline constexpr AssetKinds kAssetModels = assetKindBit(AssetKind::Model);
inline constexpr AssetKinds kAssetSounds = assetKindBit(AssetKind::Sound);
// The kinds named in `text`, comma-separated ("sheet", "model,image": data_tables.h's asset columns).
AssetKinds assetKindsFromText(std::string_view text);

// The field: `path` as read-only text (the full path on hover) and a "..." button that opens the
// picker. `id` names the field (unique in the window; ed_pick addresses it). True in the frame the pick
// changed `path` ("" after (none)).
bool assetField(const char* id, std::string& path, AssetKinds kinds);

// The renderer the thumbnails and previews load into (the editor sets it each frame).
void setAssetPickerRenderer(Renderer* r);
// Draws the picker's model preview offscreen (the editor calls it during the render, as the Assets tab's).
void assetPickerRender(Renderer& r);

// The colour of a watched folder's files (the Assets tab's sections, a field holding one).
ImVec4 assetWatchedColour();

// ed_pick: describe the open picker; `ed_pick <field> <path|none>` picks for a field as a click would
// (taken the next time the field draws).
void registerAssetPickerCommands();

} // namespace dangine
