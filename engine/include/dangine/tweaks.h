#pragma once
// Tweaks: edits made in the editor that are not baked yet (docs/engine/tweaks.md).
//
// A value is built from layers, each over the one before: the C++ default, the data table, the level
// file's entry (its "components"), then the tweaks. A tweak sets one reflected field (reflect.h) of
// one component, for every entity of a kind or for one placed entity (a level and its entry index).
// They are kept in one file per game in the source tree (game/<game>/editor/tweaks.json), applied at
// spawn and live, until they are baked into their real home or reverted. Release builds ignore them.
#include <dangine/registry.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace dangine {

struct Scene;

struct Tweak {
    enum class Scope { Kind, Entity };
    Scope scope = Scope::Kind;
    std::string kind;       // Kind: the prefab kind (Name::kind)
    std::string level;      // Entity: the level file's name (World::name)
    int index = -1;         // Entity: its entry in the level's "entities"
    std::string component;  // the reflected component's type name ("Tint")
    std::string field;      // its field's snake_case name ("color")
    nlohmann::json value;   // the tweaked value (reflect.h's fieldToJson shape)
    nlohmann::json was;     // the value before the first tweak (revert puts it back)

    std::string where() const; // "kind turret" / "level gym #12"
    std::string key() const;   // where() + " Component.field": one tweak per key
};

#ifdef NDEBUG
constexpr bool kTweaksEnabled = false; // release builds: the tweaks file is never read
#else
constexpr bool kTweaksEnabled = true;
#endif

// The tweaks file (loaded on first use) and its tweaks.
std::filesystem::path tweaksPath();
const std::vector<Tweak>& tweaks();
void reloadTweaks();

// The tweak of entity `e`'s field: its own (entity scope) over its kind's; null when none.
const Tweak* findTweak(const Scene& scene, EntityId e, std::string_view component, std::string_view field);
// A tweak for `e`'s field in the given scope, built from the entity (kind or level + index); false
// when `e` has no kind (or no level entry for the entity scope), or the field is not reflected.
bool tweakFor(const Scene& scene, EntityId e, Tweak::Scope scope, std::string_view component, std::string_view field, Tweak& out);
// Adds or replaces (same key) a tweak, applies it live to the entities it covers, saves the file.
bool setTweak(Scene& scene, Tweak tweak, std::string* why = nullptr);
// Forgets a tweak and puts its old value back on the entities it covered; false when unknown.
bool revertTweak(Scene& scene, const std::string& key);
// Forgets every tweak (reverting the live entities), and saves.
void clearTweaks(Scene& scene);

// The tweaks covering entity `e`, applied (at spawn, after the level entry); the fields set.
int applyTweaks(Scene& scene, EntityId e);
// Every live entity: the fields set.
int applyTweaks(Scene& scene);

} // namespace dangine
