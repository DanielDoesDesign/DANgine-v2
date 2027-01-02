// Prefabs as JSON files of components (prefab_files.h).
#include <dangine/prefab_files.h>

#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/scene.h>
#include <dangine/scene_tree.h>
#include <dangine/tweaks.h>

#include <algorithm>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <set>
#include <utility>

namespace dangine {

namespace fs = std::filesystem;
using Json = PrefabComponents;

namespace {

struct Folder {
    std::string table, path; // the data table, and assets/<path>
    std::uint64_t seen = ~0ull; // the table's version `prefabs` was made from
    std::map<std::string, Json, std::less<>> prefabs;
};
std::vector<Folder>& folders() {
    static std::vector<Folder> f;
    return f;
}

struct Finisher {
    std::function<bool(const Registry&, EntityId)> carries;
    std::function<void(Scene&, EntityId, const Json&)> finish;
};
std::vector<Finisher>& finishers() {
    static std::vector<Finisher> f;
    return f;
}

void warnOnce(const std::string& text) {
    static std::set<std::string> said;
    if (said.insert(text).second) log::warn("{}", text);
}

// Every component type by its short name: more than one where two share it.
const std::multimap<std::string, std::string, std::less<>>& typesByName() {
    static const std::multimap<std::string, std::string, std::less<>> types = [] {
        std::multimap<std::string, std::string, std::less<>> m;
        for (const std::string& full : usedComponentTypes()) {
            const std::size_t at = full.rfind("::");
            m.emplace(at == std::string::npos ? full : full.substr(at + 2), full);
        }
        return m;
    }();
    return types;
}

// The C++ name a file's component stands for; "" (said once in the log) when there is none, or two.
std::string fullNameOf(const std::string& key) {
    const std::size_t at = key.rfind("::");
    const auto [first, last] = typesByName().equal_range(at == std::string::npos ? key : key.substr(at + 2));
    for (auto it = first; it != last; ++it)
        if (it->second == key) return key;
    if (at == std::string::npos && std::distance(first, last) == 1) return first->second;
    warnOnce(first == last ? std::format("prefabs: no component '{}'", key) : std::format("prefabs: more than one component is called '{}': give its full name", key));
    return "";
}
std::string keyOf(const ComponentType& c) { return typesByName().count(c.name) > 1 ? c.full : c.name; }

bool readJson(const fs::path& path, Json& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out = Json::parse(in, nullptr, false);
    return out.is_object();
}

// The folder's prefabs, made again when its table changed: each file's components, then the table's cells
// over them (edits not saved yet).
Folder& upToDate(Folder& f) {
    const DataTable* t = dataTable(f.table);
    if (!t || t->version() == f.seen) return f;
    f.seen = t->version();
    f.prefabs.clear();
    for (int row = 0; row < t->rowCount(); ++row) {
        Json file;
        readJson(dataTablePath(f.table) / (t->id(row) + ".json"), file);
        Json components = file.is_object() ? file.value("components", Json::object()) : Json::object();
        rowIntoComponents(*t, row, components);
        f.prefabs[t->id(row)] = std::move(components);
    }
    return f;
}

Folder* folderOf(std::string_view id) {
    for (Folder& f : folders())
        if (upToDate(f).prefabs.contains(id)) return &f;
    return nullptr;
}

// Not in a file: what it is called is the file's name, and attachChild and detachChild own its place in the tree.
bool isOwnPlace(const ComponentType& c) { return c.full == "dangine::Name" || c.full == "dangine::SceneNode" || c.full == "dangine::LevelRef"; }
// Where a copy stands is not part of the prefab.
bool isPlaceField(const ComponentType& c, const std::string& field) { return c.full == "dangine::Transform" && (field == "position" || field == "yaw_deg"); }

nlohmann::json fieldsOf(const Scene& scene, EntityId e, const ComponentType& c) {
    nlohmann::json out = nlohmann::json::object();
    const TypeInfo* t = reflectionOf(scene, e, c);
    if (!t) return out;
    const void* obj = t->get(const_cast<Registry&>(scene.registry), e);
    for (const FieldInfo& f : t->fields)
        if (!isPlaceField(c, f.name)) out[f.name] = fieldToJson(f, obj);
    return out;
}

bool writeJson(const fs::path& path, const Json& file, std::string& error) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    if (!out || !(out << file.dump(2) << "\n")) return error = std::format("can't write {}", path.string()), false;
    return true;
}

// Says what each column of a prefab table is: its component field's type, for the tables window's cells, and
// the link that shows a cell's tweak in the inspector and spreads it to the live entities (tweaks.h).
void describeColumns(const std::string& table, const DataTable& t) {
    static std::deque<TypeInfo> types; // kept: the tables window holds on to them
    TypeInfo row{.name = table};
    for (int c = 1; c < t.columnCount(); ++c) {
        const std::string& column = t.columnName(c);
        const std::size_t dot = column.rfind('.');
        const TypeInfo* type = dot == std::string::npos ? nullptr : findType(column.substr(0, dot));
        const FieldInfo* f = type ? type->field(column.substr(dot + 1)) : nullptr;
        if (!f) continue;
        row.fields.push_back(*f);
        row.fields.back().name = column;
        linkTableColumn(type->name, f->name, table, column);
    }
    const TypeInfo* before = tableType(table);
    if (!before || !std::ranges::equal(before->fields, row.fields, {}, &FieldInfo::name, &FieldInfo::name)) reflectTable(table, types.emplace_back(std::move(row)));
}

// Writes a prefab's file (the source tree's and the one next to the game), forgets the tweaks of the fields
// it now holds (`settled`, "Health.max": a tweak left on one would hide it), and reads the folder again.
bool commitFile(const Folder& folder, std::string_view id, const Json& file, const std::vector<std::string>& settled, std::string& error) {
    const std::string name = std::string(id) + ".json", table = folder.table;
    if (!sourceAssets().empty() && !writeJson(sourceAssets() / folder.path / name, file, error)) return false;
    if (!writeJson(fs::path(executableDir()) / "assets" / folder.path / name, file, error)) return false;
    std::vector<std::string> keys;
    for (const Tweak& t : tweaks()) {
        const bool here = t.scope == Tweak::Scope::Cell ? t.table == table && t.row == id : t.scope == Tweak::Scope::Kind && t.kind == id;
        const std::string field = t.scope == Tweak::Scope::Cell ? t.column : t.component + "." + t.field;
        if (here && std::ranges::find(settled, field) != settled.end()) keys.push_back(t.key());
    }
    for (const std::string& key : keys) dropTweak(key);
    std::string ignored;
    reloadDataTable(table, ignored);
    return true;
}

} // namespace

void addPrefabFolder(std::string_view table, std::string_view folder) {
    bindTableToPrefabs(table, folder);
    if (std::ranges::find(folders(), table, &Folder::table) != folders().end()) return;
    folders().push_back({.table = std::string(table), .path = std::string(folder)});
    onDataTableChanged(table, [name = std::string(table)](const DataTable& t) { describeColumns(name, t); });
}

std::vector<std::string> prefabFilesOf(std::string_view table) {
    std::vector<std::string> out;
    for (Folder& f : folders())
        if (f.table == table)
            for (const auto& [id, components] : upToDate(f).prefabs) out.push_back(id);
    return out;
}

const Json* prefabComponents(std::string_view id) {
    Folder* f = folderOf(id);
    return f ? &f->prefabs.find(id)->second : nullptr;
}

std::string prefabFilePath(std::string_view id) {
    const Folder* f = folderOf(id);
    return f ? std::format("{}/{}.json", f->path, id) : std::string();
}

bool readPrefabComponent(std::string_view id, const TypeInfo& type, void* out) {
    const Json* all = prefabComponents(id);
    const auto it = all ? all->find(type.name) : Json::const_iterator();
    if (!all || it == all->end()) return false;
    for (const auto& [name, value] : it->items())
        if (const FieldInfo* f = type.field(name)) fieldFromJson(*f, out, value);
    return true;
}

bool writePrefabComponent(std::string_view id, const TypeInfo& type, const void* before, const void* value, std::string& message) {
    const Folder* folder = folderOf(id);
    Json file;
    if (!folder || !readJson(dataTablePath(folder->table) / (std::string(id) + ".json"), file)) return message = std::format("{} has no prefab file that reads", id), false;
    std::vector<std::string> settled;
    for (const FieldInfo& f : type.fields) {
        const nlohmann::json now = fieldToJson(f, value);
        if (now == fieldToJson(f, before)) continue;
        file["components"][type.name][f.name] = Json(now);
        settled.push_back(type.name + "." + f.name);
    }
    if (settled.empty()) return message = "Nothing to save: no value was changed", true;
    if (!commitFile(*folder, id, file, settled, message)) return false;
    message = std::format("Saved {}.json", id);
    return true;
}

EntityId spawnPrefabFile(Scene& scene, std::string_view id, const glm::vec3& position, float yawDeg) {
    const Json* file = prefabComponents(id);
    if (!file) return kNoEntity;
    const Json all = *file; // a finisher may change a table
    Registry& reg = scene.registry;
    const EntityId e = reg.create();
    reg.add<Name>(e, {std::string(id)});
    reg.add<Transform>(e);
    for (const auto& [key, fields] : all.items()) {
        const std::string full = fullNameOf(key);
        if (full.empty()) continue;
        addComponentByName(scene, e, full); // false: on it already (Transform)
        const TypeInfo* t = reflectionOf(scene, e, {key.substr(key.rfind("::") == std::string::npos ? 0 : key.rfind("::") + 2), full});
        for (const auto& [name, value] : fields.items()) {
            const FieldInfo* f = t ? t->field(name) : nullptr;
            if (!f || !fieldFromJson(*f, t->get(reg, e), value))
                warnOnce(std::format("prefab {}: {}.{} {}", id, key, name, f ? "does not take " + value.dump() : std::string("is not a field the editor knows")));
        }
    }
    Transform& t = *reg.get<Transform>(e);
    t.position = position, t.yawDeg = yawDeg;
    for (const Finisher& f : finishers())
        if (f.carries(reg, e)) f.finish(scene, e, all);
    return e;
}

void finishPrefabs(std::function<bool(const Registry&, EntityId)> carries, std::function<void(Scene&, EntityId, const Json&)> finish) {
    finishers().push_back({std::move(carries), std::move(finish)});
}

PrefabCopy rememberPrefab(const Scene& scene, EntityId e) {
    PrefabCopy out;
    for (const ComponentType& c : componentTypes(scene, e)) out[c.full] = fieldsOf(scene, e, c);
    return out;
}

bool savePrefabFile(const Scene& scene, EntityId e, std::string_view id, const PrefabCopy& made, std::string& message) {
    const Folder* folder = folderOf(id);
    if (!folder) return message = std::format("{} has no prefab file", id), false;
    const std::string name = std::string(id) + ".json";
    Json file;
    if (!readJson(dataTablePath(folder->table) / name, file)) return message = std::format("{} does not read as JSON", name), false;
    Json& components = file["components"];
    if (!components.is_object()) components = Json::object();
    const std::vector<ComponentType> now = componentTypes(scene, e);
    std::vector<std::string> changes, settled; // what the message lists; the fields whose tweaks are in the file now

    for (auto it = components.begin(); it != components.end();) {
        const std::string key = it.key(), full = fullNameOf(key);
        if (full.empty() || std::ranges::any_of(now, [&](const ComponentType& c) { return c.full == full; })) {
            ++it;
            continue;
        }
        changes.push_back("removed " + key);
        for (const auto& [field, value] : it->items()) settled.push_back(key + "." + field);
        it = components.erase(it);
    }
    for (const ComponentType& c : now) {
        if (isOwnPlace(c)) continue;
        const auto before = made.find(c.full);
        const bool isNew = before == made.end();
        const std::string key = keyOf(c);
        if (isNew && !components.contains(key)) components[key] = Json::object(), changes.push_back("added " + key);
        const TypeInfo* type = reflectionOf(scene, e, c);
        if (!type || type->live) continue; // the game writes those while it runs
        const nlohmann::json fields = fieldsOf(scene, e, c);
        for (const FieldInfo& f : type->fields) {
            if (!fields.contains(f.name) || (!isNew && before->second.value(f.name, nlohmann::json()) == fields[f.name])) continue;
            components[key][f.name] = Json(fields[f.name]);
            settled.push_back(key + "." + f.name);
            if (!isNew) changes.push_back(std::format("{}.{}", key, f.name));
        }
    }
    if (changes.empty()) return message = "Nothing to save: no value was changed by hand", true;

    if (!commitFile(*folder, id, file, settled, message)) return false;
    message = std::format("Saved {}: ", name);
    for (std::size_t i = 0; i < changes.size(); ++i) message += (i ? ", " : "") + changes[i];
    return true;
}

} // namespace dangine
