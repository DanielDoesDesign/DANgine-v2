#pragma once
// Squadfare's characters (assets/data/characters.json, the source's AgentVisualDatabase): a visual
// id names sheets tried in order (the dev-only Premium sheets first), then the committed placeholder.
#include <string>
#include <vector>

namespace dangine {
class Renderer;
}
namespace dangine::sprites8 {
struct Sheet;
}

namespace squadfare {

// Every character id, then "random" (the editor's Choice list "characters").
std::vector<std::string> characterIds();
// The sheet for an id ("random" picks one); the placeholder when none of its sheets load.
const dangine::sprites8::Sheet* characterSheet(dangine::Renderer& r, const std::string& id);
// The torso sheet of a two-layer character ("torsos"); nullptr when it has none.
const dangine::sprites8::Sheet* characterTorso(dangine::Renderer& r, const std::string& id);

} // namespace squadfare
