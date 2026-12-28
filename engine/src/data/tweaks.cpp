// Tweaks (tweaks.h): kept in game/<game>/editor/tweaks.json, applied at spawn, to tables and live.
#include <dangine/tweaks.h>

#include <dangine/components.h>
#include <dangine/data_tables.h>
#include <dangine/files.h>
#include <dangine/log.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <fstream>
#include <set>
#include <sstream>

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
    std::vector<std::string> dropped; // keys baked lately: another process leaves their values as they are
    std::vector<TableLink> links;
    std::function<Scene*()> scene;
    // The file as this process last read or wrote it: another process's write shows as a change.
    bool fileSeen = false;
    fs::file_time_type stamp{};
    std::string text;
    std::uint64_t generation = 0; // moves when the file changed under this process
    std::chrono::steady_clock::time_point polled{};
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

// Remembers the file as it is now on disk (after reading or writing it).
void noteFile(const std::string& text) {
    State& s = state();
    std::error_code ec;
    s.stamp = fs::last_write_time(tweaksPath(), ec);
    s.fileSeen = !ec;
    s.text = text;
}

std::string readText(const fs::path& path, bool& ok) {
    std::ifstream in(path, std::ios::binary);
    ok = static_cast<bool>(in);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// The tweaks (and the lately baked keys) in a file's text; false when it does not parse.
bool parseTweaks(const std::string& text, std::vector<Tweak>& out, std::vector<std::string>& dropped) {
    const json doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.contains("tweaks")) return false;
    for (const json& j : doc["tweaks"]) {
        Tweak t;
        if (fromJson(j, t)) out.push_back(std::move(t));
    }
    if (const auto it = doc.find("dropped"); it != doc.end() && it->is_array())
        for (const json& k : *it)
            if (k.is_string()) dropped.push_back(k.get<std::string>());
    return true;
}

void load() {
    State& s = state();
    s.loaded = true;
    s.list.clear(), s.dropped.clear();
    if (!kTweaksEnabled) return;
    bool ok = false;
    const std::string text = readText(tweaksPath(), ok);
    noteFile(ok ? text : std::string());
    if (!ok) return;
    if (!parseTweaks(text, s.list, s.dropped)) return log::warn("tweaks: cannot read {}", tweaksPath().string());
    log::info("tweaks: {} from {}", s.list.size(), tweaksPath().string());
}

std::vector<Tweak>& list() {
    if (!state().loaded) load();
    return state().list;
}

void save() {
    if (!kTweaksEnabled) return;
    State& s = state();
    json doc = {{"tweaks", json::array()}};
    for (const Tweak& t : list()) doc["tweaks"].push_back(toJson(t));
    if (!s.dropped.empty()) doc["dropped"] = s.dropped;
    const fs::path path = tweaksPath();
    std::error_code ec;
    if (list().empty() && !fs::exists(path, ec)) return; // nothing to keep: no file
    fs::create_directories(path.parent_path(), ec);
    const std::string text = doc.dump(2) + "\n";
    {
        std::ofstream out(path, std::ios::binary);
        if (!out) return log::warn("tweaks: cannot write {}", path.string());
        out << text;
    }
    noteFile(text);
}

void forgetDropped(const std::string& key) { std::erase(state().dropped, key); }

bool syncFromDisk(); // below: another process's writes, taken before an edit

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
    syncFromDisk();
    forgetDropped(tweak.key());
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

namespace {
// A Kind or Entity tweak gone (already out of the list): its entities back to the old value, or to a
// wider tweak where an entity's own goes.
void putBack(Scene& scene, const Tweak& gone) {
    if (gone.was.is_null()) return;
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

// Another process (the game, the studio) changed the file: take its list and bring this process's
// tables and live entities in line. A table that lost cell tweaks is read from its CSV again (they
// were reverted or baked: the file says which), then gets the tweaks left.
void applyFromDisk(const std::vector<Tweak>& before) {
    State& s = state();
    Scene* scene = liveScene();
    const auto find = [](const std::vector<Tweak>& in, const std::string& key) -> const Tweak* {
        for (const Tweak& t : in)
            if (t.key() == key) return &t;
        return nullptr;
    };
    std::set<std::string> reload;
    std::vector<Tweak> goneCells;
    for (const Tweak& o : before) {
        if (find(s.list, o.key())) continue;
        if (o.scope == Tweak::Scope::Cell) reload.insert(o.table), goneCells.push_back(o);
        else if (scene && std::ranges::find(s.dropped, o.key()) == s.dropped.end()) putBack(*scene, o);
    }
    for (const std::string& table : reload) {
        std::string message;
        reloadDataTable(table, message); // applies the cell tweaks left
    }
    for (const Tweak& g : goneCells)
        if (const DataTable* t = dataTable(g.table); t && t->findRow(g.row) >= 0 && t->findColumn(g.column) >= 0)
            spreadCell(scene, g.table, g.row, g.column, t->cell(t->findRow(g.row), t->findColumn(g.column)));
    for (const Tweak& n : s.list) {
        const Tweak* o = find(before, n.key());
        if (o && o->value == n.value) continue;
        if (n.scope == Tweak::Scope::Cell) {
            if (!reload.contains(n.table)) setStoreCell(n, text(n.value));
            spreadCell(scene, n.table, n.row, n.column, text(n.value));
        } else if (scene) {
            spread(*scene, n, n.value);
        }
    }
}

// Reads the file again when another process wrote it since this one last read or wrote it.
bool syncFromDisk() {
    State& s = state();
    if (!kTweaksEnabled) return false;
    if (!s.loaded) return load(), false;
    std::error_code ec;
    const fs::path path = tweaksPath();
    const fs::file_time_type stamp = fs::last_write_time(path, ec);
    const bool there = !ec;
    if (there == s.fileSeen && (!there || stamp == s.stamp)) return false;
    bool ok = false;
    const std::string text = there ? readText(path, ok) : std::string();
    if (there && !ok) return false; // being written: next time
    if (text == s.text) return s.stamp = stamp, s.fileSeen = there, false;
    std::vector<Tweak> now;
    std::vector<std::string> dropped;
    if (there && !parseTweaks(text, now, dropped)) return false; // half written: next time
    const std::vector<Tweak> before = std::move(s.list);
    s.list = std::move(now), s.dropped = std::move(dropped);
    noteFile(text);
    ++s.generation;
    log::info("tweaks: {} changed on disk, {} tweak(s)", path.filename().string(), s.list.size());
    applyFromDisk(before);
    return true;
}
} // namespace

bool pollTweaks() {
    State& s = state();
    const auto now = std::chrono::steady_clock::now();
    if (!kTweaksEnabled || now - s.polled < std::chrono::milliseconds(250)) return false;
    s.polled = now;
    return syncFromDisk();
}

std::uint64_t tweaksGeneration() { return state().generation; }

void reloadTweaks() {
    State& s = state();
    const std::vector<Tweak> before = s.loaded ? s.list : std::vector<Tweak>();
    load();
    ++s.generation;
    applyFromDisk(before);
}

bool revertTweak(Scene& scene, const std::string& key) {
    syncFromDisk();
    std::vector<Tweak>& l = list();
    const auto it = std::ranges::find_if(l, [&](const Tweak& t) { return t.key() == key; });
    if (it == l.end()) return false;
    const Tweak gone = *it;
    l.erase(it);
    forgetDropped(key);
    if (gone.scope == Tweak::Scope::Cell) {
        if (gone.was.is_string()) {
            setStoreCell(gone, text(gone.was));
            spreadCell(&scene, gone.table, gone.row, gone.column, text(gone.was));
        }
    } else {
        putBack(scene, gone);
    }
    save();
    return true;
}

bool dropTweak(const std::string& key) {
    syncFromDisk();
    const auto n = std::erase_if(list(), [&](const Tweak& t) { return t.key() == key; });
    if (!n) return false;
    std::vector<std::string>& d = state().dropped;
    forgetDropped(key);
    d.push_back(key);
    if (d.size() > 64) d.erase(d.begin());
    save();
    return true;
}

void clearTweaks(Scene& scene) {
    syncFromDisk();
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
    syncFromDisk();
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
    syncFromDisk();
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
