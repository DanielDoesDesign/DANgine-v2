#pragma once
// Designs (docs/engine/designs.md): a look made of primitives (primitives.h), mocked up in the studio's
// Mockup tab and saved as a generic JSON file (assets/designs/<name>.json): a building, an enemy, a
// projectile. Each part is a shape with its params, a transform, a colour and an opacity. The design's
// origin is its pivot (it stands on y 0) and -z is its front (the engine's heading 0), so a projectile
// flies toward -z. `notes` is free text: how the thing should look and behave, for whoever reads it.
//
//   design::Design d;
//   design::load("plasma_bolt", d);                 // assets/designs/plasma_bolt.json
//   MeshData m = design::partMesh(d.parts[0]);      // centred like the primitive, before the transform
//   glm::mat4 at = design::partMatrix(d.parts[0]);  // the part in the design's space
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

namespace dangine::design {

// Model: an existing model file (OBJ or .vox, as AssetCache::model) at `model`, standing on y 0, sized
// by the part's scale: a game's thing brought in to be sized against the rest.
enum class Shape { Box, Sphere, Capsule, Cylinder, Prism, Model };
inline constexpr const char* kShapeNames[] = {"box", "sphere", "capsule", "cylinder", "prism", "model"};

// The kinds a design may be; free text in the file, these are the editor's suggestions.
inline constexpr const char* kKinds[] = {"building", "enemy", "character", "projectile", "prop", "vehicle", "effect", "other"};

struct Part {
    std::string name = "part";
    Shape shape = Shape::Box;
    // Shape params (Godot's, as primitives.h): box and prism use `size`; sphere and capsule `radius`
    // and `height`; cylinder `top`, `bottom` (a cone when one is 0) and `height`, with `band` a
    // middle radius at `middleAt` of the height.
    glm::vec3 size{1.0f};
    float radius = 0.5f, height = 1.0f;
    float top = 0.5f, bottom = 0.5f;
    bool band = false;        // cylinder: a middle band of its own radius (prim::bandedCylinder)
    float middle = 0.5f;      // ... its radius
    float middleAt = 0.5f;    // ... its height, 0 the bottom to 1 the top
    int segments = 16, rings = 8;
    float leftToRight = 0.5f; // prism: where its top sits across the width
    bool hemisphere = false;  // sphere: a dome standing on its flat base
    bool faceted = false;     // flat shading: cut facets (prim::faceted)
    std::string model;        // model: its file ("assets/models/guns/pistol/pistol.obj")
    // The game's thing it was brought in from (a reference look's folder and name, look_references.h):
    // the Mockup's "Apply to game" sends its size back there. Empty: none.
    std::string linkFolder, linkName;
    // Transform in the design's space: position, then yaw / pitch / roll in degrees (as Transform:
    // yaw about y, then pitch about the local x, then roll about the local z), then scale.
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f, pitchDeg = 0.0f, rollDeg = 0.0f;
    glm::vec3 scale{1.0f};
    glm::vec3 colour{0.8f};
    float opacity = 1.0f; // below 1: see-through (alpha blended)
    bool hidden = false;  // left out of the view (kept in the file)
};

// A thing of the game set beside the design for comparison, at its in-game size (the Mockup tab draws
// it in a row; never picked or edited, and nothing reads it but the editor).
struct Reference {
    std::string source = "prefab"; // "prefab": a prefab's look (PrefabRegistry::look); "look": look_references.h
    std::string folder;            // "look": its folder; "prefab": the prefab's group, for the list
    std::string name;
    float yawDeg = 0.0f;
    bool hidden = false;
};

struct Design {
    std::string name;
    std::string kind = "other";
    std::string notes; // free text: what it is, how it looks and moves, for people and agents
    int gridCells = 8;       // the backdrop grid: cells per side (each a metre, as the game's ground)
    std::vector<Part> parts;
    std::vector<Reference> references;
};

MeshData partMesh(const Part& part);         // the shape, centred on its origin (a model: empty, load its file)
glm::mat4 partMatrix(const Part& part);      // its transform in the design's space
// The whole design as one mesh in its own space, for a game to draw (a projectile's look): each shown
// part's shape placed by its transform, its colour in the vertex colours (prim::draw3D keeps them).
// Model parts and hidden ones are left out.
MeshData mesh(const Design& design);

nlohmann::json toJson(const Design& design);
// False (and `error` says why) when `j` is not a design; unknown keys are ignored, missing ones default.
bool fromJson(const nlohmann::json& j, Design& out, std::string* error = nullptr);

// Files: assets/designs/<name>.json next to the executable (and in the source tree's assets, when the
// game set one: setSourceAssets). Names use a-z, 0-9, _ and -.
bool validName(const std::string& name);
std::vector<std::string> list();             // the saved designs' names, sorted
bool load(const std::string& name, Design& out, std::string* error = nullptr);
bool save(const std::string& name, const Design& design, std::string* error = nullptr);

} // namespace dangine::design
