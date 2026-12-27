// Tweaks (tweaks.h): kept in game/<game>/editor/tweaks.json, applied at spawn and live.
#include <dangine/tweaks.h>

#include <dangine/components.h>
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
    return scope == Scope::Kind ? "kind " + kind : std::format("level {} #{}", level, index);
}

std::string Tweak::key() const { return where() + " " + component + "." + field; }

namespace {

struct State {
    bool loaded = false;
    std::vector<Tweak> list;
};

State& state() {
    static State s;
    return s;
}

json toJson(const Tweak& t) {
    json j = {{"component", t.component}, {"field", t.field}, {"value", t.value}};
    if (t.scope == Tweak::Scope::Kind) j["kind"] = t.kind;
    else j["level"] = t.level, j["index"] = t.index;
    if (!t.was.is_null()) j["was"] = t.was;
    return j;
}

bool fromJson(const json& j, Tweak& t) {
    if (!j.is_object() || !j.contains("component") || !j.contains("field") || !j.contains("value")) return false;
    t.component = j.value("component", ""), t.field = j.value("field", ""), t.value = j["value"];
    t.was = j.value("was", json());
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

bool covers(const Scene& scene, const Tweak& t, EntityId e) {
    if (t.scope == Tweak::Scope::Kind) return !t.kind.empty() && kindOf(scene, e) == t.kind;
    return t.index >= 0 && t.level == scene.world.name && levelIndexOf(scene, e) == t.index;
}

// The field, if `e` carries the tweak's component and it is reflected.
void* fieldObject(Scene& scene, EntityId e, const Tweak& t, const FieldInfo** field) {
    const TypeInfo* type = findType(t.component);
    if (!type || !type->component || !type->has(scene.registry, e)) return nullptr;
    *field = type->field(t.field);
    return *field ? type->get(scene.registry, e) : nullptr;
}

bool setOn(Scene& scene, EntityId e, const Tweak& t, const json& value) {
    const FieldInfo* f = nullptr;
    void* obj = fieldObject(scene, e, t, &f);
    return obj && fieldFromJson(*f, obj, value);
}

// Puts `value` on every live entity the tweak covers, where no narrower tweak of the same field
// (an entity's own over its kind's) says otherwise.
void spread(Scene& scene, const Tweak& t, const json& value) {
    for (EntityId e : std::vector<EntityId>(scene.registry.entities())) {
        if (!covers(scene, t, e)) continue;
        const Tweak* own = findTweak(scene, e, t.component, t.field);
        setOn(scene, e, t, own && own->key() != t.key() && own->scope == Tweak::Scope::Entity ? own->value : value);
    }
}

} // namespace

fs::path tweaksPath() {
    if (!sourceAssets().empty()) return sourceAssets().parent_path() / "editor" / "tweaks.json";
    return fs::path(executableDir()) / "tweaks.json";
}

const std::vector<Tweak>& tweaks() { return list(); }

void reloadTweaks() { load(); }

const Tweak* findTweak(const Scene& scene, EntityId e, std::string_view component, std::string_view field) {
    const Tweak* kind = nullptr;
    for (const Tweak& t : list()) {
        if (t.component != component || t.field != field || !covers(scene, t, e)) continue;
        if (t.scope == Tweak::Scope::Entity) return &t;
        kind = &t;
    }
    return kind;
}

bool tweakFor(const Scene& scene, EntityId e, Tweak::Scope scope, std::string_view component, std::string_view field, Tweak& out) {
    const TypeInfo* type = findType(component);
    const FieldInfo* f = type && type->component ? type->field(field) : nullptr;
    if (!f) return false;
    out = {};
    out.scope = scope, out.component = std::string(component), out.field = std::string(field);
    if (scope == Tweak::Scope::Kind) {
        out.kind = kindOf(scene, e);
        if (out.kind.empty()) return false;
    } else {
        out.level = scene.world.name, out.index = levelIndexOf(scene, e);
        if (out.index < 0 || out.level.empty()) return false;
    }
    if (type->has(scene.registry, e)) out.value = fieldToJson(*f, type->get(const_cast<Registry&>(scene.registry), e));
    return true;
}

bool setTweak(Scene& scene, Tweak tweak, std::string* why) {
    const auto fail = [&](std::string m) { if (why) *why = std::move(m); return false; };
    if (!kTweaksEnabled) return fail("tweaks are off in release builds");
    const TypeInfo* type = findType(tweak.component);
    const FieldInfo* f = type && type->component ? type->field(tweak.field) : nullptr;
    if (!f) return fail(std::format("{}.{} is not a reflected component field", tweak.component, tweak.field));
    std::vector<Tweak>& l = list();
    const auto same = std::ranges::find_if(l, [&](const Tweak& t) { return t.key() == tweak.key(); });
    if (same != l.end()) tweak.was = same->was;
    else if (tweak.was.is_null()) {
        // The value before: from the first live entity it covers, before the tweak lands.
        for (EntityId e : scene.registry.entities()) {
            const FieldInfo* field = nullptr;
            if (const void* obj = covers(scene, tweak, e) ? fieldObject(scene, e, tweak, &field) : nullptr) {
                tweak.was = fieldToJson(*field, obj);
                break;
            }
        }
    }
    // Check the value's shape on a scratch copy of the field.
    bool fits = false;
    for (EntityId e : scene.registry.entities()) {
        const FieldInfo* field = nullptr;
        void* obj = covers(scene, tweak, e) ? fieldObject(scene, e, tweak, &field) : nullptr;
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
    if (!gone.was.is_null()) {
        // Back to the old value, or to the kind's tweak where an entity's own goes.
        for (EntityId e : std::vector<EntityId>(scene.registry.entities())) {
            if (!covers(scene, gone, e)) continue;
            const Tweak* other = findTweak(scene, e, gone.component, gone.field);
            setOn(scene, e, gone, other ? other->value : gone.was);
        }
    }
    save();
    return true;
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
            if (t.scope == scope && covers(scene, t, e)) n += setOn(scene, e, t, t.value);
    return n;
}

int applyTweaks(Scene& scene) {
    int n = 0;
    for (EntityId e : std::vector<EntityId>(scene.registry.entities())) n += applyTweaks(scene, e);
    return n;
}

} // namespace dangine
