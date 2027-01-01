#pragma once
// Squadfare's characters (assets/data/characters.json, the source's AgentVisualDatabase and
// EnemyVisualDatabase): a visual id names sheets tried in order (the dev-only Premium sheets first);
// a type (PlayableCharacter, EnemyMob) groups the ids "random" picks among, as each source database.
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
// The types ("types" in characters.json).
std::vector<std::string> characterTypes();
// The sheet for an id ("random" picks one within `type`; every character when the type has no list).
// Null when none of its sheets load: nothing stands in.
const dangine::sprites8::Sheet* characterSheet(dangine::Renderer& r, const std::string& id, const std::string& type = {});

} // namespace squadfare
