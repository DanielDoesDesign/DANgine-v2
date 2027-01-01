#pragma once
// Prefabs: a game's named recipes that assemble components into an entity ("chest", "torch"...).
// The game fills in the registry (Scene::prefabs) once; the engine's level loading, streaming,
// cutscenes and editor spawn through it and never name a prefab themselves. Functions rather than a
// table, because a game's list can change while it runs (a data-table row can be a prefab).
#include <dangine/registry.h>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

namespace dangine {

struct Scene;
struct MeshData;

// What a level-file param of a prefab holds (the editor offers suggestions by kind).
enum class ParamKind {
    Level, // a level name (assets/maps/<name>.json)
    Spawn, // a spawn point name
    Flag,  // a game flag (quest:<id>:accepted, a dungeon's "clears" flag...)
    Text,  // a message shown to the player
    Choice, // one of a named list the game fills (registerParamChoices): the editor shows a dropdown
};

// One param a prefab reads from its level-file entry ({"type", "pos", "yaw", ...params}).
struct ParamSpec {
    const char* key;
    ParamKind kind;
    const char* fallback; // the value the game uses when the key is absent
    const char* help;
    const char* list = nullptr; // Choice: the list's name (paramChoices)
};

// Named lists of choices for Choice params, filled by the game (its data: characters, weapons...),
// read by the editor's Properties dropdowns. `fn` is called each time the list is shown.
inline std::unordered_map<std::string, std::function<std::vector<std::string>()>>& paramChoiceLists() {
    static std::unordered_map<std::string, std::function<std::vector<std::string>()>> lists;
    return lists;
}
inline void registerParamChoices(const std::string& list, std::function<std::vector<std::string>()> fn) {
    paramChoiceLists()[list] = std::move(fn);
}
inline std::vector<std::string> paramChoices(std::string_view list) {
    const auto it = paramChoiceLists().find(std::string(list));
    return it == paramChoiceLists().end() ? std::vector<std::string>{} : it->second();
}

// What a prefab looks like, as plain data (the prototype): the editor's ghost and thumbnails draw it
// with nothing of the game spawned (no colliders, no team, no brain). Parts stand on the prefab's
// feet, in its own space (yaw 0); previewScene (prefab_look.h) builds them.
struct PrefabLook {
    enum class Kind { Model, Shape, Mesh, Sprite, Lamp };
    struct Part {
        Kind kind = Kind::Shape;
        std::string path;          // Model: the model file; Sprite: its texture
        std::string shape = "box"; // Shape: box, sphere, cylinder or ramp (primitives.h), standing on y 0
        std::shared_ptr<const MeshData> mesh; // Mesh: a mesh of the game's (primitives.h, centred), uploaded once
        glm::vec3 size{1.0f};      // Shape: metres; Model, Mesh: its scale; Sprite: width, height (x, y)
        glm::vec3 offset{0.0f};    // from the feet
        float yawDeg = 0.0f, pitchDeg = 0.0f; // Model, Shape, Mesh: turned, then tilted (Transform's)
        float lift = 0.0f;         // Model, Sprite: metres up (ModelVisual::lift, SpriteVisual::lift)
        bool ground = false;       // Model: its lowest point on the feet (lift from its bounds)
        glm::vec3 colour{1.0f};
        // Sprite: a texture the game already holds (a sheet's atlas), used before `path`; the frame of it
        // (u0, v0, u1, v1); turned to face the camera as the game draws it (SpriteFacing::Camera), else
        // upright. Drawn as a sprite where it can be (lookSprites), as a card otherwise.
        std::uint32_t texture = 0; // a TextureHandle (renderer.h)
        glm::vec4 uv{0.0f, 0.0f, 1.0f, 1.0f};
        bool faceCamera = false;
        float depthOffset = 0.0f; // Sprite: toward the camera in depth only (a layer over another: SpriteStyle::depthOffset)
    };
    std::vector<Part> parts;
};

struct PrefabRegistry {
    // Every prefab name, in the game's order (the editor's palette).
    std::function<const std::vector<std::string_view>&()> names;
    // Creates `kind` at `position` (feet) facing `yawDeg`; kNoEntity for an unknown kind.
    std::function<EntityId(std::string_view kind, const glm::vec3& position, float yawDeg)> spawn;
    // Optional, for the editor: the params `kind` reads from its level entry, and the outliner
    // folder it goes in ("" or unset: "Level").
    std::function<std::span<const ParamSpec>(std::string_view kind)> params;
    std::function<std::string_view(std::string_view kind)> group;
    std::vector<std::string_view> groups; // the folders in order (others follow them; "Level" last unless listed)
    // Optional, for the editor's scene tree: an outer folder over the group folders that an entity's row
    // goes in (a game's team, say: "Team 1" > "Buildings" > its row); "" or unset: none. Sections are
    // listed first, in name order, each holding its own group folders.
    std::function<std::string(const Registry&, EntityId)> section;
    // Optional, for the editor's ghost and thumbnails: what `kind` looks like (no parts: it does not
    // say, and a small box stands in). Chained like the rest: answer your
    // own kinds, pass the others to the previous one.
    std::function<PrefabLook(std::string_view kind)> look;
    // The engine's own prefabs (lights, primitives): the editor's Place panel lists these, a game's
    // place panel the rest (Editor::placePalette).
    std::vector<std::string_view> engineOwned;
    // Optional, for older level files (level_pos.h): a param of `kind`'s entry that raised its own point
    // above its position (a light's "height") and how far, for this entry. The editor's upgrade to
    // format 2 adds that to "pos" y and drops the param. {"", 0}: none.
    std::function<std::pair<std::string, float>(std::string_view kind, const nlohmann::json& entry)> liftParam;

    bool isEngine(std::string_view kind) const { return std::ranges::find(engineOwned, kind) != engineOwned.end(); }
    std::span<const ParamSpec> paramsOf(std::string_view kind) const { return params ? params(kind) : std::span<const ParamSpec>(); }
    std::string_view groupOf(std::string_view kind) const {
        const std::string_view g = group ? group(kind) : std::string_view();
        return g.empty() ? std::string_view("Level") : g;
    }

    // spawn, or kNoEntity when no game has registered.
    EntityId create(std::string_view kind, const glm::vec3& position, float yawDeg = 0.0f) const {
        return spawn ? spawn(kind, position, yawDeg) : kNoEntity;
    }
    // names, or an empty list when no game has registered.
    const std::vector<std::string_view>& list() const {
        static const std::vector<std::string_view> none;
        return names ? names() : none;
    }
};

} // namespace dangine
