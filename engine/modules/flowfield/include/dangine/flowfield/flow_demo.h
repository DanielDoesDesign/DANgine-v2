#pragma once
// A test helper for flow fields: `ff_demo [size]` lays a demo terrain into a FlowFields (a walled
// square, a wall across the middle with one gap, a 1 m plateau with a ramp), aims the field "demo"
// at the far corner and walks a simple mover there: a plain entity (Transform only) that follows
// the smoothed heading at ff_demo_speed, never taking a move the field would not. Scenarios and MCP
// check it through the ff_mover_* watches. Until a level's own movers use flow fields (the lead
// hooks them up), this is how a game shows the module working.
#include <dangine/flowfield/flow_fields.h>
#include <dangine/registry.h>

#include <glm/vec3.hpp>

namespace dangine {
struct CVar;
}

namespace dangine::flowfield {

// The demo terrain: size x size tiles (at least 16). Start and goal are its two northern inner corners.
HeightGrid demoTerrain(int size);
glm::vec3 demoStart(int size);
glm::vec3 demoGoal(int size);

class FlowDemo {
public:
    explicit FlowDemo(FlowFields& flow) : flow_(&flow) {}
    ~FlowDemo();
    // ff_demo and the ff_mover_* watches; the mover entity goes into `registry`.
    void attach(Registry& registry);
    void detach();
    void start(int size); // what ff_demo does
    void tick(float dt);  // fixed tick: moves the mover

    struct Mover {
        bool active = false, arrived = false;
        glm::vec3 pos{0.0f}, goal{0.0f};
        EntityId entity = kNoEntity;
        int ticks = 0;        // ticks spent moving
        int blockedTicks = 0; // ticks it stood in an impassable tile (0 expected)
        int badMoves = 0;     // tile changes the field would not allow (0 expected)
    };
    const Mover& mover() const { return mover_; }

private:
    FlowFields* flow_;
    Registry* registry_ = nullptr;
    CVar* speed_ = nullptr;
    Mover mover_;
    bool attached_ = false;
};

} // namespace dangine::flowfield
