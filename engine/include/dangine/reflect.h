#pragma once
// Opt-in reflection (docs/engine/reflect.md): a small table of a struct's fields (name, label, type,
// range) built once, so tools can show and edit any reflected struct without code per type: the
// editor's component inspector, the tweaks (tweaks.h), data table rows read into a struct (readRow).
// The structs stay plain: no base class, nothing per object, no scripting.
//
//   // once at start (a game: from its init; the engine: registerCoreReflection):
//   DANGINE_REFLECT_COMPONENT(LightSource,
//       DANGINE_COLOUR(color, "Colour"),
//       DANGINE_FIELD(radius, "Radius", 0.5f, 40.0f),
//       DANGINE_FIELD(height));
//   DANGINE_REFLECT(MobArchetype, DANGINE_FIELD(speedFactor), ...); // a plain struct (per-kind data)
//
// A field's name is its member in snake_case ("speedFactor" -> "speed_factor"): the column of a data
// table and the key of a tweak. Its label defaults to "Speed factor". Field types: bool, int (and
// enums the size of an int), float, glm::vec2 / vec3 / vec4 (DANGINE_COLOUR for a colour),
// std::string; anything else does not compile. DANGINE_CHOICE names an enum's values: tools show a
// dropdown, and files hold the name ("building") instead of its number.
#include <dangine/registry.h>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <nlohmann/json_fwd.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace dangine {

class DataTable;

enum class FieldType { Bool, Int, Float, Vec2, Vec3, Vec4, Colour3, Colour4, String };

struct FieldInfo {
    std::string name;        // snake_case: a data table's column, a tweak's key
    std::string label;       // for tools
    FieldType type = FieldType::Float;
    float min = 0.0f, max = 0.0f; // a drag's range (both 0: none)
    std::function<void*(void*)> at; // the field inside an object of its type
    std::vector<std::string> choices; // Int: a name per value, from 0 (an enum's); none: a plain number
};

struct TypeInfo {
    std::string name;
    std::vector<FieldInfo> fields;
    bool component = false; // an ECS component (reflectedComponents), else a plain struct
    bool live = false;      // run-time state (DANGINE_REFLECT_LIVE): tools show it read only, never a tweak
    std::function<bool(const Registry&, EntityId)> has; // components only
    std::function<void*(Registry&, EntityId)> get;      // components only (null when absent)
    const FieldInfo* field(std::string_view name) const;
};

namespace reflect {
std::string snakeCase(std::string_view member); // "speedFactor" -> "speed_factor"
std::string labelOf(std::string_view member);   // "speedFactor" -> "Speed factor"
const TypeInfo& add(TypeInfo info);             // kept for the whole run (stable address)

template <class M> constexpr FieldType fieldType(bool colour) {
    if constexpr (std::is_same_v<M, bool>) return FieldType::Bool;
    else if constexpr (std::is_same_v<M, int>) return FieldType::Int;
    else if constexpr (std::is_enum_v<M>) {
        static_assert(sizeof(M) == sizeof(int), "a reflected enum must be the size of an int");
        return FieldType::Int;
    } else if constexpr (std::is_same_v<M, float>) return FieldType::Float;
    else if constexpr (std::is_same_v<M, glm::vec2>) return FieldType::Vec2;
    else if constexpr (std::is_same_v<M, glm::vec3>) return colour ? FieldType::Colour3 : FieldType::Vec3;
    else if constexpr (std::is_same_v<M, glm::vec4>) return colour ? FieldType::Colour4 : FieldType::Vec4;
    else if constexpr (std::is_same_v<M, std::string>) return FieldType::String;
    else static_assert(sizeof(M) == 0, "unsupported reflected field type");
}

template <class T, class M>
FieldInfo field(const char* member, M T::*ptr, bool colour, const char* label = nullptr, float min = 0.0f, float max = 0.0f) {
    FieldInfo f;
    f.name = snakeCase(member);
    f.label = label ? label : labelOf(member);
    f.type = fieldType<M>(colour);
    f.min = min, f.max = max;
    f.at = [ptr](void* obj) -> void* { return &(static_cast<T*>(obj)->*ptr); };
    return f;
}

template <class T, class M> FieldInfo choice(const char* member, M T::*ptr, std::vector<std::string> names) {
    static_assert(std::is_enum_v<M>, "only an enum's values have names");
    FieldInfo f = field(member, ptr, false);
    f.choices = std::move(names);
    return f;
}

template <class T> const TypeInfo*& slot() {
    static const TypeInfo* info = nullptr;
    return info;
}
} // namespace reflect

// Registers T's fields (call once). A component also gets has / get on an entity.
template <class T> const TypeInfo& reflectType(std::string name, std::vector<FieldInfo> fields) {
    const TypeInfo& info = reflect::add({std::move(name), std::move(fields)});
    reflect::slot<T>() = &info;
    return info;
}
template <class T> const TypeInfo& reflectComponent(std::string name, std::vector<FieldInfo> fields, bool live = false) {
    TypeInfo t{std::move(name), std::move(fields), true, live};
    t.has = [](const Registry& r, EntityId e) { return r.has<T>(e); };
    t.get = [](Registry& r, EntityId e) -> void* { return r.get<T>(e); };
    const TypeInfo& info = reflect::add(std::move(t));
    reflect::slot<T>() = &info;
    return info;
}
// T's fields, or null when T is not reflected.
template <class T> const TypeInfo* typeOf() { return reflect::slot<T>(); }
const TypeInfo* findType(std::string_view name);
// Every reflected component, in the order registered.
std::vector<const TypeInfo*> reflectedComponents();
// The engine's own components (Transform, SpriteVisual, LightSource, ...): once, at start.
void registerCoreReflection();

// A field's value as JSON (bool, number, [x, y, z], string) and back (false: wrong shape).
nlohmann::json fieldToJson(const FieldInfo& f, const void* obj);
bool fieldFromJson(const FieldInfo& f, void* obj, const nlohmann::json& value);
// As a data table cell ("1.5", "1;0.5;0" for vectors) and back (false: not that type's text; an
// empty cell leaves the field as it is).
std::string fieldToText(const FieldInfo& f, const void* obj);
bool fieldFromText(const FieldInfo& f, void* obj, std::string_view text);
// The row's cells into `obj`, a column per field (missing columns and empty cells left as they
// are); the number of fields set.
int readRow(const TypeInfo& type, const DataTable& table, int row, void* obj);
template <class T> int readRow(const DataTable& table, int row, T& obj) {
    const TypeInfo* t = typeOf<T>();
    return t ? readRow(*t, table, row, &obj) : 0;
}
// {"Tint": {"color": [1, 0.5, 0]}, ...} onto entity `e`'s reflected components it carries (a level
// entry's "components", the layer before the tweaks); the fields set.
int componentsFromJson(Registry& reg, EntityId e, const nlohmann::json& components);
// "name = value" per field, one per line (tools, MCP).
std::string describe(const TypeInfo& type, const void* obj);

} // namespace dangine

#define DANGINE_FIELD(member, ...) ::dangine::reflect::field(#member, &Self::member, false __VA_OPT__(, ) __VA_ARGS__)
// A field whose table column (and tweak key) is not its member in snake_case: DANGINE_FIELD_AS(expandTime, "expand").
#define DANGINE_FIELD_AS(member, column, ...) ::dangine::reflect::field(column, &Self::member, false __VA_OPT__(, ) __VA_ARGS__)
// An enum by the names of its values, in order from 0: DANGINE_CHOICE(style, "health", "building", "wave").
#define DANGINE_CHOICE(member, ...) ::dangine::reflect::choice(#member, &Self::member, {__VA_ARGS__})
#define DANGINE_COLOUR(member, ...) ::dangine::reflect::field(#member, &Self::member, true __VA_OPT__(, ) __VA_ARGS__)
#define DANGINE_REFLECT(T, ...) \
    ::dangine::reflectType<T>(#T, [] { using Self = T; return std::vector<::dangine::FieldInfo>{__VA_ARGS__}; }())
#define DANGINE_REFLECT_COMPONENT(T, ...) \
    ::dangine::reflectComponent<T>(#T, [] { using Self = T; return std::vector<::dangine::FieldInfo>{__VA_ARGS__}; }())
// A component of run-time state (an agent's intent, its brain's state): shown live and read only.
#define DANGINE_REFLECT_LIVE(T, ...) \
    ::dangine::reflectComponent<T>(#T, [] { using Self = T; return std::vector<::dangine::FieldInfo>{__VA_ARGS__}; }(), true)
