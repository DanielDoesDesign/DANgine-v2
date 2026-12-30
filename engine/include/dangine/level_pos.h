#pragma once
// A placed entity's "pos" in a level file.
//
// Format 2 (the level's "format": 2): "pos" is [x, y, z], read as written; the entity sits where it
// was put, wherever that is in space. Older files hold [x, z] (or [x, y, z] from the Godot export,
// whose y is not read) and an optional "lift": those stand on the floor under them (the terrain, the
// tiles, a storey, a scene's floor), "lift" metres above it. The editor turns an older file into
// format 2 when it opens it (the y each entity spawned at), so the next save writes [x, y, z].
// The level's own floors never move a format 2 entity: terrain and tile edits leave it where it is.
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <optional>

namespace dangine {

inline constexpr int kLevelFormat = 2;

// The level reads its entities' y as written ("format" 2 or later).
template <class Json> bool absoluteLevel(const Json& level) {
    return level.is_object() && level.contains("format") && level["format"].is_number() && level["format"].template get<int>() >= kLevelFormat;
}

// x and z, from [x, z] or [x, y, z]; (0, 0) without a "pos".
template <class Json> glm::vec2 entryXZ(const Json& e) {
    if (!e.is_object() || !e.contains("pos") || !e["pos"].is_array() || e["pos"].size() < 2) return glm::vec2(0.0f);
    const Json& p = e["pos"];
    return {p[0].template get<float>(), p[p.size() >= 3 ? 2 : 1].template get<float>()};
}

// y, when "pos" has three numbers.
template <class Json> std::optional<float> entryY(const Json& e) {
    if (!e.is_object() || !e.contains("pos") || !e["pos"].is_array() || e["pos"].size() < 3) return std::nullopt;
    return e["pos"][1].template get<float>();
}

// A coordinate as the file keeps it: millimetres, rounded in double (a float stored as is prints as
// 69.4020004272461).
inline double posValue(float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; }

// "scale": one number (even) or [x, y, z] (per axis, in the entity's own axes); 1 without one.
template <class Json> glm::vec3 entryScale(const Json& e) {
    if (!e.is_object() || !e.contains("scale")) return glm::vec3(1.0f);
    const Json& s = e["scale"];
    if (s.is_number()) return glm::vec3(s.template get<float>());
    if (s.is_array() && s.size() == 3) return {s[0].template get<float>(), s[1].template get<float>(), s[2].template get<float>()};
    return glm::vec3(1.0f);
}
// Writes "scale": none at 1, one number when even, else [x, y, z] (hundredths).
template <class Json> void setEntryScale(Json& e, glm::vec3 s) {
    const auto r = [](float v) { return std::round(static_cast<double>(v) * 100.0) / 100.0; };
    if (glm::all(glm::lessThan(glm::abs(s - glm::vec3(1.0f)), glm::vec3(1e-4f)))) e.erase("scale");
    else if (std::abs(s.x - s.y) < 1e-4f && std::abs(s.x - s.z) < 1e-4f) e["scale"] = r(s.x);
    else e["scale"] = {r(s.x), r(s.y), r(s.z)};
}

// An older file's height above the floor ("lift", metres); 0 without one.
template <class Json> float entryLift(const Json& e) {
    return e.is_object() && e.contains("lift") && e["lift"].is_number() ? e["lift"].template get<float>() : 0.0f;
}

} // namespace dangine
