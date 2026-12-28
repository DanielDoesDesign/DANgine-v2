#pragma once
// Tweaks: edits made in the editor that are not baked yet (docs/engine/tweaks.md).
//
// A value is built from layers, each over the one before: the C++ default, the data table, the level
// file's entry (its "components"), then the tweaks. A tweak is one of:
//   - Kind: one reflected field (reflect.h) of one component, for every entity of a kind;
//   - Entity: the same for one placed entity (a level and its entry index);
//   - Cell: one data table cell (table, row id, column), applied to the table when it loads.
// They are kept in one file per game in the source tree (game/<game>/editor/tweaks.json), applied at
// spawn and live, until they are baked into their real home or reverted. Release builds ignore them.
//
// A game links a component field to the table column it is filled from (the row is the entity's
// kind): the inspector then shows a cell tweak on the field, and an edit for the whole kind becomes
// a cell tweak, baked into the CSV with the table.
#include <dangine/registry.h>

#include <nlohmann/json.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace dangine {

struct Scene;
class DataTable;

struct Tweak {
    enum class Scope { Kind, Entity, Cell };
    Scope scope = Scope::Kind;
    std::string kind;       // Kind: the prefab kind (Name::kind)
    std::string level;      // Entity: the level file's name (World::name)
    int index = -1;         // Entity: its entry in the level's "entities"
    std::string component;  // Kind, Entity: the reflected component's type name ("Tint")
    std::string field;      // Kind, Entity: its field's snake_case name ("color")
    std::string table, row, column; // Cell: the data table, the row's id, the column
    nlohmann::json value;   // the tweaked value (reflect.h's fieldToJson shape; Cell: the cell's text)
    nlohmann::json was;     // the value before the first tweak (revert puts it back)

    std::string where() const; // "kind turret" / "level gym #12" / "table mobs zombie_grunt"
    std::string key() const;   // where() + " Component.field" (Cell: + " column"): one tweak per key
};

#ifdef NDEBUG
constexpr bool kTweaksEnabled = false; // release builds: the tweaks file is never read
#else
constexpr bool kTweaksEnabled = true;
#endif

// The tweaks file (loaded on first use) and its tweaks.
std::filesystem::path tweaksPath();
const std::vector<Tweak>& tweaks();
// Reads the file again, bringing the tables and the live scene in line with it.
void reloadTweaks();
// The game and the studio share the file: each frame (at most every 250 ms) the engine reads it again
// when another process wrote it, and applies the difference; true then. Edits re-read it first too, so
// one process never writes over the other's tweaks.
bool pollTweaks();
// Moves each time the file changed under this process (the tables window rebuilds its highlights).
std::uint64_t tweaksGeneration();
// The scene live tweaks reach (table edits spread to linked fields); set by the scene commands.
void setTweaksScene(std::function<Scene*()> source);

// Component field <- table column, the row being the entity's kind (several tables may fill one field).
struct TableLink {
    std::string component, field, table, column;
};
void linkTableColumn(std::string component, std::string field, std::string table, std::string column);
// The link that fills `e`'s field: one whose table has a row named as `e`'s kind; null when none.
const TableLink* tableLinkFor(const Scene& scene, EntityId e, std::string_view component, std::string_view field);

// The tweak of entity `e`'s field: its own (entity scope), else its kind's, else its linked cell's.
const Tweak* findTweak(const Scene& scene, EntityId e, std::string_view component, std::string_view field);
// A tweak for `e`'s field in the given scope, built from the entity: Entity (level + index) or Kind
// (a Cell tweak instead when the field is linked to a table row of its kind). False when `e` has no
// kind (or no level entry for Entity), or the field is not reflected.
bool tweakFor(const Scene& scene, EntityId e, Tweak::Scope scope, std::string_view component, std::string_view field, Tweak& out);
// Adds or replaces (same key) a tweak, applies it live (a Cell to its table and the linked fields),
// saves the file.
bool setTweak(Scene& scene, Tweak tweak, std::string* why = nullptr);
// Forgets a tweak and puts its old value back where it applied; false when unknown.
bool revertTweak(Scene& scene, const std::string& key);
// Forgets a tweak, leaving every value as it is: it was baked into its real home. False when unknown.
bool dropTweak(const std::string& key);
// Forgets every tweak (reverting the live values), and saves.
void clearTweaks(Scene& scene);

// The tweaks covering entity `e` (Kind, then Entity), applied (at spawn, after the level entry).
int applyTweaks(Scene& scene, EntityId e);
// Every live entity: the fields set.
int applyTweaks(Scene& scene);

// Cell tweaks and the data tables (the engine's store and the tables window):
// the table's cell tweaks onto it (the store, after loading it); the cells set.
int applyCellTweaks(std::string_view table, DataTable& t);
// Replaces the table's cell tweaks (the tables window's edits against the file), spreading them to
// the linked fields of the live scene; saves.
void setTableTweaks(std::string_view table, std::vector<Tweak> cells);
// Forgets the table's cell tweaks: baked (saved into the CSV) or reverted (`putBack`: the old values
// go back on the linked fields; the store reloads the table itself).
void clearTableTweaks(std::string_view table, bool putBack);

} // namespace dangine
