// Tweaks (tweaks.h): kept in game/<game>/editor/tweaks.json, applied at spawn, to tables and live.
#include <dangine/tweaks.h>

#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>

#include <algorithm>
#include <format>
#include <fstream>

namespace dangine {

namespace fs = std::filesystem;
using json = nlohmann::json;

std::string Tweak::where() const {
    switch (scope) {
    case Scope::Kind: return "kind " + kind;
    case Scope::Entity: return std::format("level {} #{}", level, index);
    case Scope::Cell: return std::format("table {} {}", table, row);
    }
    return {};
}

std::string Tweak::key() const { return where() + " " + (scope == Scope::Cell ? column : component + "." + field); }

namespace {

struct State {
    bool loaded = false;
    std::vector<Tweak> list;
    std::vector<TableLink> links;
    std::function<Scene*()> scene;
};

State& state() {
    static State s;
    return s;
}

json toJson(const Tweak& t) {
    json j;
    if (t.scope == Tweak::Scope::Cell) {
        j = {{"table", t.table}, {"row", t.row}, {"column", t.column}};
    } else {
        j = {{"component", t.component}, {"field", t.field}};
        if (t.scope == Tweak::Scope::Kind) j["kind"] = t.kind;
        else j["level"] = t.level, j["index"] = t.index;
    }
    j["value"] = t.value;
    if (!t.was.is_null()) j["was"] = t.was;
    return j;
}

bool fromJson(const json& j, Tweak& t) {
    if (!j.is_object() || !j.contains("value")) return false;
    t.value = j["value"], t.was = j.value("was", json());
    if (j.contains("table")) {
        t.scope = Tweak::Scope::Cell, t.table = j.value("table", ""), t.row = j.value("row", ""), t.column = j.value("column", "");
        return !t.table.empty() && !t.row.empty() && !t.column.empty() && t.value.is_string();
    }
    t.component = j.value("component", ""), t.field = j.value("field", "");
    if (j.contains("kind")) t.scope = Tweak::Scope::Kind, t.kind = j.value("kind", "");
    else if (j.contains("level")) t.scope = Tweak::Scope::Entity, t.level = j.value("level", ""), t.index = j.value("index", -1);
    else return false;
    return !t.component.empty() && !t.field.empty();
}

void load() {
    State& s = state();
    s.loaded = true;
    s.list.clear();
    if (!kTweaksEnabled) return;
    std::ifstream in(tweaksPath());
    if (!in) return;
    const json doc = json::parse(in, nullptr, false);
    if (doc.is_discarded() || !doc.contains("tweaks")) return log::warn("tweaks: cannot read {}", tweaksPath().string());
    for (const json& j : doc["tweaks"]) {
        Tweak t;
        if (fromJson(j, t)) s.list.push_back(std::move(t));
    }
    log::info("tweaks: {} from {}", s.list.size(), tweaksPath().string());
}

std::vector<Tweak>& list() {
    if (!state().loaded) load();
    return state().list;
}

void save() {
    if (!kTweaksEnabled) return;
    json doc = {{"tweaks", json::array()}};
    for (const Tweak& t : list()) doc["tweaks"].push_back(toJson(t));
    const fs::path path = tweaksPath();
    std::error_code ec;
    if (list().empty() && !fs::exists(path, ec)) return; // nothing to keep: no file
    fs::create_directories(path.parent_path(), ec);
    std::ofstream out(path);
    if (out) out << doc.dump(2) << "\n";
    else log::warn("tweaks: cannot write {}", path.string());
}

const std::string& kindOf(const Scene& scene, EntityId e) {
    static const std::string none;
    const Name* n = scene.registry.get<Name>(e);
    return n ? n->kind : none;
}

int levelIndexOf(const Scene& scene, EntityId e) {
    const LevelRef* r = scene.registry.get<LevelRef>(e);
    return r ? r->index : -1;
}

// Kind and Entity tweaks: does it cover `e`? (Cell tweaks reach entities through links only.)
bool covers(const Scene& scene, const Tweak& t, EntityId e) {
    if (t.scope == Tweak::Scope::Kind) return !t.kind.empty() && kindOf(scene, e) == t.kind;
    if (t.scope == Tweak::Scope::Entity) return t.index >= 0 && t.level == scene.world.name && levelIndexOf(scene, e) == t.index;
    return false;
}

// The field, if `e` carries the component and it is reflected.
void* fieldObject(Scene& scene, EntityId e, std::string_view component, std::string_view field, const FieldInfo** f) {
    const TypeInfo* type = findType(component);
    if (!type || !type->component || !type->has(scene.registry, e)) return nullptr;
    *f = type->field(field);
    return *f ? type->get(scene.registry, e) : nullptr;
}

bool setOn(Scene& scene, EntityId e, std::string_view component, std::string_view field, const json& value) {
    const FieldInfo* f = nullptr;
    void* obj = fieldObject(scene, e, component, field, &f);
    return obj && fieldFromJson(*f, obj, value);
}

// Puts `value` on every live entity the tweak covers, where no narrower tweak of the same field
// (an entity's own over its kind's) says otherwise.
void spread(Scene& scene, const Tweak& t, const json& value) {
    for (EntityId e : std::vector<EntityId>(scene.registry.entities())) {
        if (!covers(scene, t, e)) continue;
        const Tweak* own = findTweak(scene, e, t.component, t.field);
        setOn(scene, e, t.component, t.field, own && own->key() != t.key() && own->scope == Tweak::Scope::Entity ? own->value : value);
    }
}

// A cell's text onto the linked fields of the live entities of its row's kind (none overriding it).
void spreadCell(Scene* scene, std::string_view table, std::string_view row, std::string_view column, const std::string& text) {
    if (!scene) return;
    for (const TableLink& l : state().links) {
        if (l.table != table || l.column != column) continue;
        for (EntityId e : std::vector<EntityId>(scene->registry.entities())) {
            if (kindOf(*scene, e) != row) continue;
            const Tweak* own = findTweak(*scene, e, l.component, l.field);
            if (own && own->scope != Tweak::Scope::Cell) continue;
            const FieldInfo* f = nullptr;
            if (void* obj = fieldObject(*scene, e, l.component, l.field, &f)) fieldFromText(*f, obj, text);
        }
    }
}

Scene* liveScene() { return state().scene ? state().scene() : nullptr; }

std::string text(const json& j) { return j.is_string() ? j.get<std::string>() : std::string(); }

// The cell in the engine's table store, set to `value` (false: no such table, row or column).
bool setStoreCell(const Tweak& t, const std::string& value) {
    DataTable* table = dataTable(t.table);
    const int r = table ? table->findRow(t.row) : -1, c = table ? table->findColumn(t.column) : -1;
    if (r < 0 || c < 0) return false;
    if (table->cell(r, c) != value) table->setCell(r, c, value);
    return true;
}

} // namespace

fs::path tweaksPath() {
    if (!sourceAssets().empty()) return sourceAssets().parent_path() / "editor" / "tweaks.json";
    return fs::path(executableDir()) / "tweaks.json";
}

const std::vector<Tweak>& tweaks() { return list(); }

void reloadTweaks() { load(); }

void setTweaksScene(std::function<Scene*()> source) { state().scene = std::move(source); }

void linkTableColumn(std::string component, std::string field, std::string table, std::string column) {
    std::vector<TableLink>& links = state().links;
    const auto same = [&](const TableLink& l) { return l.component == component && l.field == field && l.table == table; };
    if (const auto it = std::ranges::find_if(links, same); it != links.end()) it->column = std::move(column);
    else links.push_back({std::move(component), std::move(field), std::move(table), std::move(column)});
}

const TableLink* tableLinkFor(const Scene& scene, EntityId e, std::string_view component, std::string_view field) {
    const std::string& kind = kindOf(scene, e);
    if (kind.empty()) return nullptr;
    for (const TableLink& l : state().links) {
        if (l.component != component || l.field != field) continue;
        if (const DataTable* t = dataTable(l.table); t && t->findRow(kind) >= 0) return &l;
    }
    return nullptr;
}

const Tweak* findTweak(const Scene& scene, EntityId e, std::string_view component, std::string_view field) {
    const Tweak* kind = nullptr;
    for (const Tweak& t : list()) {
        if (t.scope == Tweak::Scope::Cell || t.component != component || t.field != field || !covers(scene, t, e)) continue;
        if (t.scope == Tweak::Scope::Entity) return &t;
        kind = &t;
    }
    if (kind) return kind;
    if (const TableLink* l = tableLinkFor(scene, e, component, field)) {
        const std::string& row = kindOf(scene, e);
        for (const Tweak& t : list())
            if (t.scope == Tweak::Scope::Cell && t.table == l->table && t.row == row && t.column == l->column) return &t;
    }
    return nullptr;
}

bool tweakFor(const Scene& scene, EntityId e, Tweak::Scope scope, std::string_view component, std::string_view field, Tweak& out) {
    const TypeInfo* type = findType(component);
    const FieldInfo* f = type && type->component ? type->field(field) : nullptr;
    if (!f) return false;
    out = {};
    void* obj = type->has(scene.registry, e) ? type->get(const_cast<Registry&>(scene.registry), e) : nullptr;
    if (scope != Tweak::Scope::Entity) {
        if (kindOf(scene, e).empty()) return false;
        if (const TableLink* l = tableLinkFor(scene, e, component, field)) { // the whole kind: its table row
            out.scope = Tweak::Scope::Cell, out.table = l->table, out.row = kindOf(scene, e), out.column = l->column;
            if (obj) out.value = fieldToText(*f, obj);
            return true;
        }
        out.scope = Tweak::Scope::Kind, out.kind = kindOf(scene, e);
    } else {
        out.scope = Tweak::Scope::Entity, out.level = scene.world.name, out.index = levelIndexOf(scene, e);
        if (out.index < 0 || out.level.empty()) return false;
    }
    out.component = std::string(component), out.field = std::string(field);
    if (obj) out.value = fieldToJson(*f, obj);
    return true;
}

bool setTweak(Scene& scene, Tweak tweak, std::string* why) {
    const auto fail = [&](std::string m) { if (why) *why = std::move(m); return false; };
    if (!kTweaksEnabled) return fail("tweaks are off in release builds");
    std::vector<Tweak>& l = list();
    const auto same = std::ranges::find_if(l, [&](const Tweak& t) { return t.key() == tweak.key(); });
    if (tweak.scope == Tweak::Scope::Cell) {
        if (!tweak.value.is_string()) return fail("a cell tweak's value is the cell's text");
        DataTable* table = dataTable(tweak.table);
        const int r = table ? table->findRow(tweak.row) : -1, c = table ? table->findColumn(tweak.column) : -1;
        if (r < 0 || c < 0) return fail(std::format("no cell {} {} {}", tweak.table, tweak.row, tweak.column));
        if (same != l.end()) tweak.was = same->was;
        else if (tweak.was.is_null()) tweak.was = table->cell(r, c);
        if (same != l.end()) *same = tweak;
        else l.push_back(tweak);
        setStoreCell(tweak, text(tweak.value));
        spreadCell(&scene, tweak.table, tweak.row, tweak.column, text(tweak.value));
        save();
        return true;
    }
    const TypeInfo* type = findType(tweak.component);
    const FieldInfo* f = type && type->component ? type->field(tweak.field) : nullptr;
    if (!f) return fail(std::format("{}.{} is not a reflected component field", tweak.component, tweak.field));
    if (same != l.end()) tweak.was = same->was;
    else if (tweak.was.is_null()) {
        // The value before: from the first live entity it covers, before the tweak lands.
        for (EntityId e : scene.registry.entities()) {
            const FieldInfo* field = nullptr;
            if (const void* obj = covers(scene, tweak, e) ? fieldObject(scene, e, tweak.component, tweak.field, &field) : nullptr) {
                tweak.was = fieldToJson(*field, obj);
                break;
            }
        }
    }
    // Check the value's shape on the first covered entity (put back at once).
    bool fits = false;
    for (EntityId e : scene.registry.entities()) {
        const FieldInfo* field = nullptr;
        void* obj = covers(scene, tweak, e) ? fieldObject(scene, e, tweak.component, tweak.field, &field) : nullptr;
        if (!obj) continue;
        const json old = fieldToJson(*field, obj);
        fits = fieldFromJson(*field, obj, tweak.value);
        fieldFromJson(*field, obj, old);
        break;
    }
    if (!fits && !tweak.was.is_null()) return fail(std::format("{} does not fit {}.{}", tweak.value.dump(), tweak.component, tweak.field));
    if (same != l.end()) *same = tweak;
    else l.push_back(tweak);
    spread(scene, tweak, tweak.value);
    save();
    return true;
}

bool revertTweak(Scene& scene, const std::string& key) {
    std::vector<Tweak>& l = list();
    const auto it = std::ranges::find_if(l, [&](const Tweak& t) { return t.key() == key; });
    if (it == l.end()) return false;
    const Tweak gone = *it;
    l.erase(it);
    if (gone.scope == Tweak::Scope::Cell) {
        if (gone.was.is_string()) {
            setStoreCell(gone, text(gone.was));
            spreadCell(&scene, gone.table, gone.row, gone.column, text(gone.was));
        }
    } else if (!gone.was.is_null()) {
        // Back to the old value, or to a wider tweak where an entity's own goes.
        for (EntityId e : std::vector<EntityId>(scene.registry.entities())) {
            if (!covers(scene, gone, e)) continue;
            const Tweak* other = findTweak(scene, e, gone.component, gone.field);
            if (other && other->scope == Tweak::Scope::Cell) {
                const FieldInfo* f = nullptr;
                if (void* obj = fieldObject(scene, e, gone.component, gone.field, &f)) fieldFromText(*f, obj, text(other->value));
            } else {
                setOn(scene, e, gone.component, gone.field, other ? other->value : gone.was);
            }
        }
    }
    save();
    return true;
}

bool dropTweak(const std::string& key) {
    const auto n = std::erase_if(list(), [&](const Tweak& t) { return t.key() == key; });
    if (n) save();
    return n > 0;
}

void clearTweaks(Scene& scene) {
    while (!list().empty()) revertTweak(scene, list().back().key());
    save();
}

int applyTweaks(Scene& scene, EntityId e) {
    if (!kTweaksEnabled || list().empty()) return 0;
    int n = 0;
    // Kind first, then the entity's own over it.
    for (const Tweak::Scope scope : {Tweak::Scope::Kind, Tweak::Scope::Entity})
        for (const Tweak& t : list())
            if (t.scope == scope && covers(scene, t, e)) n += setOn(scene, e, t.component, t.field, t.value);
    return n;
}

int applyTweaks(Scene& scene) {
    int n = 0;
    for (EntityId e : std::vector<EntityId>(scene.registry.entities())) n += applyTweaks(scene, e);
    return n;
}

int applyCellTweaks(std::string_view table, DataTable& t) {
    if (!kTweaksEnabled) return 0;
    int n = 0;
    for (const Tweak& tw : list()) {
        if (tw.scope != Tweak::Scope::Cell || tw.table != table) continue;
        const int r = t.findRow(tw.row), c = t.findColumn(tw.column);
        if (r < 0 || c < 0) continue;
        t.setCell(r, c, text(tw.value));
        ++n;
    }
    return n;
}

void setTableTweaks(std::string_view table, std::vector<Tweak> cells) {
    if (!kTweaksEnabled) return;
    std::vector<Tweak>& l = list();
    std::vector<Tweak> gone;
    for (const Tweak& t : l)
        if (t.scope == Tweak::Scope::Cell && t.table == table) gone.push_back(t);
    std::erase_if(l, [&](const Tweak& t) { return t.scope == Tweak::Scope::Cell && t.table == table; });
    Scene* scene = liveScene();
    for (Tweak& t : cells) {
        t.scope = Tweak::Scope::Cell, t.table = std::string(table);
        std::erase_if(gone, [&](const Tweak& g) { return g.key() == t.key(); });
        spreadCell(scene, t.table, t.row, t.column, text(t.value));
        l.push_back(std::move(t));
    }
    for (const Tweak& g : gone) spreadCell(scene, g.table, g.row, g.column, text(g.was)); // edits undone
    save();
}

void clearTableTweaks(std::string_view table, bool putBack) {
    std::vector<Tweak>& l = list();
    std::vector<Tweak> gone;
    for (const Tweak& t : l)
        if (t.scope == Tweak::Scope::Cell && t.table == table) gone.push_back(t);
    if (gone.empty()) return;
    std::erase_if(l, [&](const Tweak& t) { return t.scope == Tweak::Scope::Cell && t.table == table; });
    if (putBack)
        for (const Tweak& g : gone) spreadCell(liveScene(), g.table, g.row, g.column, text(g.was));
    save();
}

} // namespace dangine
