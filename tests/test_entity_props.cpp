// The level editor's entity params schema (dangine/editor/entity_props.h): what each prefab type
// reads from its level file entry, and the level / flag lists offered in the Properties panel.
#include "entity_params.h"

#include <doctest/doctest.h>

#include <algorithm>

TEST_CASE("entity params: crypt entrances read to / door / requires / sealed") {
    for (const char* key : {"to", "door", "requires", "sealed"}) CHECK(findEntityParam("crypt", key) != nullptr);
    CHECK(findEntityParam("crypt", "to")->kind == dangine::ParamKind::Level);
    CHECK(findEntityParam("crypt", "door")->kind == dangine::ParamKind::Spawn);
    CHECK(findEntityParam("crypt", "requires")->kind == dangine::ParamKind::Flag);
    CHECK(std::string(findEntityParam("crypt", "sealed")->fallback) == "The way is barred.");
    CHECK(findEntityParam("crypt", "pos") == nullptr); // the caller's
    CHECK(findEntityParam("exit", "to") != nullptr);
}

TEST_CASE("entity params: types without params fall back to the common set") {
    CHECK(entityParamSpecs("slime").size() == entityParamSpecs("no_such_type").size());
    CHECK(findEntityParam("slime", "to") == nullptr);
    CHECK(findEntityParam("", "requires") == nullptr);
}

TEST_CASE("entity params: level and flag lists come from the maps folder") {
    const std::filesystem::path maps = std::filesystem::path(DANGINE_SOURCE_DIR) / "game/sandbox/assets/maps";
    const std::vector<std::string> levels = dangine::levelNames(maps);
    CHECK(std::is_sorted(levels.begin(), levels.end()));
    CHECK(std::find(levels.begin(), levels.end(), "overworld") != levels.end());
    CHECK(std::find(levels.begin(), levels.end(), "crypt_depths") != levels.end());
    const std::vector<std::string> flags = dangine::listFlags(maps);
    CHECK(std::find(flags.begin(), flags.end(), "quest:crypt:accepted") != flags.end());
    CHECK(dangine::levelNames(maps / "missing").empty());
}
