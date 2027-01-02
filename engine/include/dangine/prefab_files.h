#pragma once
// Prefab files (docs/engine/prefab_files.md): a prefab as data, like a .tscn. One JSON file each, holding
// the components of the thing and their values:
//
//   assets/prefabs/buildings/turret.json
//   { "components": { "Health": { "max": 250 }, "Building": { "cost": 5 }, "Wreckable": {} } }
//
// A component is named by its type's short name ("Health"), or its full one where two share it
// ("squadfare::Interactable"). Its fields are its reflected ones (reflect.h): those left out keep their C++
// default. Every folder of prefab files is also a data table (data_tables.h), a row per prefab and a column
// per field ("Health.max"), so the Tables tab and its tweaks work on the same values.
//
//   addPrefabFolder("buildings", "prefabs/buildings");          // once, after the components are reflected
//   finishPrefabsWith<Building>([](Scene& s, EntityId e, const PrefabComponents&) { ... }); // its collision box
//   const EntityId e = spawnPrefabFile(scene, "turret", at, yawDeg);
//   Building b;  readPrefabComponent("turret", b);              // its values, with nothing made
//
// Main thread only. A prefab is one entity: what code adds to it (child parts, a loaded model) is not in its file.
#include <dangine/reflect.h>
#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <nlohmann/json.hpp>

#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
using PrefabComponents = nlohmann::ordered_json; // component name -> its fields

// The files of assets/<folder> are prefabs, and the data table `table`. Once the components are reflected:
// their fields say what each column holds.
void addPrefabFolder(std::string_view table, std::string_view folder);
// The prefabs of a folder, by its table, in file name order.
std::vector<std::string> prefabFilesOf(std::string_view table);
// A prefab's components as they are now, its table's unsaved edits included; null: no such prefab file.
// Good until the next change.
const PrefabComponents* prefabComponents(std::string_view id);
// Its file, from the assets folder ("prefabs/buildings/turret.json"); "" when it has none.
std::string prefabFilePath(std::string_view id);

// Fills `out` from the prefab's component of that type; false (out as it was) when it has none.
bool readPrefabComponent(std::string_view id, const TypeInfo& type, void* out);
template <class T> bool readPrefabComponent(std::string_view id, T& out) {
    const TypeInfo* type = typeOf<T>();
    return type && readPrefabComponent(id, *type, &out);
}

// Writes the fields of `value` that differ from the prefab's component into its file (an editor of one
// component: a gun's). A tweak left on a field written goes: the file holds it now.
// `before`: the component as the file has it.
bool writePrefabComponent(std::string_view id, const TypeInfo& type, const void* before, const void* value, std::string& message);
template <class T> bool writePrefabComponent(std::string_view id, const T& value, std::string& message) {
    T before;
    readPrefabComponent(id, before);
    return writePrefabComponent(id, *typeOf<T>(), &before, &value, message);
}

// The prefab as an entity: Name, Transform (at `position`, facing `yawDeg`), its file's components, then what
// finishes them. kNoEntity: no such prefab file.
EntityId spawnPrefabFile(Scene& scene, std::string_view id, const glm::vec3& position, float yawDeg = 0.0f);

// What a component needs beyond its values (a model loaded, a collision box, child parts): run for every
// prefab carrying T once all its components are on it, in the order registered. Once per T.
void finishPrefabs(std::function<bool(const Registry&, EntityId)> carries, std::function<void(Scene&, EntityId, const PrefabComponents&)> finish);
template <class T> void finishPrefabsWith(std::function<void(Scene&, EntityId, const PrefabComponents&)> finish) {
    finishPrefabs([](const Registry& r, EntityId e) { return r.has<T>(e); }, std::move(finish));
}

// Saving an edited entity back into its prefab's file. What it was like when it was made is remembered first,
// so that only what was changed by hand is written: a value, a component added or removed.
using PrefabCopy = std::map<std::string, nlohmann::json>; // component's C++ name -> its fields
PrefabCopy rememberPrefab(const Scene& scene, EntityId e);
// `message`: what was saved, or why not. Its place (position, yaw) is never saved.
bool savePrefabFile(const Scene& scene, EntityId e, std::string_view id, const PrefabCopy& made, std::string& message);

} // namespace dangine
