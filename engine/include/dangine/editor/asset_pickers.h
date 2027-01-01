#pragma once
// Pickers for asset files, shared by studio tabs (the Mockup's model parts, the Weapons tab's gun model).
#include <string>

namespace dangine {

// Inside an open popup: the model files under assets/models next to the executable (OBJ and .vox, as
// AssetCache::model loads them) as the paths a game's data gives them ("assets/models/..."), read when
// the popup appears, with a filter. Returns the clicked one's path; "" until a click.
std::string pickModelFile();

} // namespace dangine
