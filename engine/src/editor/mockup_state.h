#pragma once
// The Mockup tab's state (mockup.h), shared by its panels (mockup.cpp) and its view (mockup_view.cpp).
#include <dangine/components.h>
#include <dangine/design.h>
#include <dangine/editor/bench.h>
#include <dangine/pixelcam/pixel_math.h>
#include <dangine/renderer.h>
#include <dangine/scene.h>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dangine::mockup {

struct State {
    design::Design doc;
    std::string savedAs; // the file name it was opened from or saved as; empty: never saved
    bool dirty = false;
    int selected = -1;
    std::string message;   // the last file result, shown under the buttons
    bool confirmDiscard = false; // New / Open on unsaved changes: asked once
    Bench bench;           // the view: its camera, grid, own scene and Game pixels (bench.h); snap is bench.snap
    bool outline = true;   // the picked part's box

    // The render (mockup_view.cpp).
    std::map<std::string, Draw3D> meshes; // by shape params: parts with the same shape share one
    Renderer* meshesFor = nullptr;
    // The references' row as last drawn (mockup_references.cpp), one per reference.
    struct RefSlot {
        glm::vec3 at{0.0f};   // where it stands
        glm::vec3 size{0.0f}; // its bounds once turned
        bool known = true;    // false: the game does not have it now (a box stands in)
    };
    std::vector<RefSlot> refRow;
    // The bench's scene holds an entity per part, and the references the game spawns (agents turning to
    // the camera), drawn by the engine's renderSystem as the game draws its own (mockup_scene.cpp).
    Scene* entitiesIn = nullptr;        // the scene they were made in (the bench makes a new one for a new renderer)
    std::vector<EntityId> partEntities; // one per part, in order
    struct Spawned {
        std::string key;                // what it was spawned as (the reference, where, turned)
        EntityId entity = kNoEntity;
    };
    std::vector<Spawned> spawned;       // one per reference, kNoEntity for those drawn from their look
};

State& st();
// After an edit: marks the design unsaved.
inline void changed() { st().dirty = true; }
design::Part* selectedPart();
void addPart(design::Shape shape);
void duplicateSelected();
void removeSelected();
// The shape params as a key (parts with equal keys share a mesh).
std::string meshKey(const design::Part& p);

// An entity per part: placed, shaped (st().meshes; a model part its file) and coloured as the design says.
void syncParts(Scene& own);
// A part's box in the design's space: `matrix` takes its own space (lo..hi) there. False when it has
// no shape yet (a model that does not load).
struct PartBox {
    glm::mat4 matrix{1.0f};
    glm::vec3 lo{0.0f}, hi{0.0f};
};
bool partBox(const design::Part& p, PartBox& out);
// The references' spawned entities: `want[i]` the key for reference i ("": none); a changed key
// respawns it through `spawn(i)`.
void syncSpawned(Scene& own, const std::vector<std::string>& want, const std::function<EntityId(std::size_t)>& spawn);

} // namespace dangine::mockup

namespace dangine {
struct Scene;
// The references' row (mockup_references.cpp), into the view's sub-viewport: from `startX` (the
// design's right edge) along +x; spawned ones into `own`, the bench's scene.
void mockupReferencesRender(Renderer& r, Scene& scene, Scene& own, float startX);
} // namespace dangine
