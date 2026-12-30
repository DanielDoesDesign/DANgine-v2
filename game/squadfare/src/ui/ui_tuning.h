#pragma once
// Prototyping values for the game's UI, from the ui_tuning data table (assets/data/ui_tuning.csv:
// id, value, notes). Read each time they're used, so an edit in the studio's Tables tab shows at
// once. A value that settles can move to where it belongs later.
#include <string_view>

namespace squadfare {

// The row's value; `fallback` when the table or the row is missing.
float uiTuning(std::string_view id, float fallback);

} // namespace squadfare
