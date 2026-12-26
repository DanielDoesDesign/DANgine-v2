#include <dangine/flowfield/flow_demo.h>

#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <format>
#include <initializer_list>
#include <string>

namespace dangine::flowfield {
namespace {

FlowDemo* g_demo = nullptr;
constexpr const char* kField = "demo";

constexpr std::initializer_list<const char*> kWatches = {
    "ff_mover_x", "ff_mover_y", "ff_mover_z", "ff_mover_dist", "ff_mover_arrived", "ff_mover_ticks", "ff_mover_blocked", "ff_mover_bad_moves"};

int dirOf(glm::ivec2 o) {
    for (int d = 0; d < kDirCount; ++d)
        if (kDirOffset[d] == o) return d;
    return -1;
}

// The field would let a mover cross from tile a into tile b (neighbours, or the same tile).
bool allowedMove(const CostMap& m, glm::ivec2 a, glm::ivec2 b, const FieldSettings& s) {
    if (a == b) return true;
    if (!m.inside(a.x, a.y) || !m.inside(b.x, b.y)) return false;
    const int d = dirOf(b - a);
    return d >= 0 && moveCost(m, m.index(a.x, a.y), d, s) < kUnreached;
}

float flatDistance(const glm::vec3& a, const glm::vec3& b) { return glm::length(glm::vec2(a.x - b.x, a.z - b.z)); }

} // namespace

HeightGrid demoTerrain(int size) {
    const int n = std::max(size, 16);
    HeightGrid g(n, n);
    g.blockRect(0, 0, n - 1, 0);
    g.blockRect(0, n - 1, n - 1, n - 1);
    g.blockRect(0, 0, 0, n - 1);
    g.blockRect(n - 1, 0, n - 1, n - 1);
    const int mid = n / 2;
    g.blockRect(mid, 1, mid, n - 4); // the wall; its gap is the two rows above the south border
    // A 1 m plateau east of the wall, a ramp up its south side: its other sides are cliffs.
    g.fillRect(mid + 2, mid - 2, mid + 4, mid + 1, 1.0f);
    for (int x = mid + 2; x <= mid + 4; ++x) g.setRamp(x, mid + 2, 0.0f, 1.0f, kNorth);
    return g;
}

glm::vec3 demoStart(int size) { return {2.5f, 0.0f, 2.5f}; }
glm::vec3 demoGoal(int size) { return {static_cast<float>(std::max(size, 16)) - 2.5f, 0.0f, 2.5f}; }

FlowDemo::~FlowDemo() { detach(); }

void FlowDemo::attach(Registry& registry) {
    registry_ = &registry;
    if (attached_) return;
    attached_ = true;
    g_demo = this;
    speed_ = cvars().add("ff_demo_speed", "3", "the ff_demo mover's speed, m/s");
    const auto mv = [](auto get) {
        return [get]() -> double { return g_demo ? static_cast<double>(get(g_demo->mover_)) : 0.0; };
    };
    watch("ff_mover_x", mv([](const Mover& m) { return m.pos.x; }), "the ff_demo mover: x");
    watch("ff_mover_y", mv([](const Mover& m) { return m.pos.y; }), "the ff_demo mover: ground height");
    watch("ff_mover_z", mv([](const Mover& m) { return m.pos.z; }), "the ff_demo mover: z");
    watch("ff_mover_dist", mv([](const Mover& m) { return m.active ? flatDistance(m.pos, m.goal) : -1.0f; }),
          "the ff_demo mover's distance to its goal, m (-1: no demo)");
    watch("ff_mover_arrived", mv([](const Mover& m) { return m.arrived ? 1 : 0; }), "the ff_demo mover reached its goal");
    watch("ff_mover_ticks", mv([](const Mover& m) { return m.ticks; }), "ticks the ff_demo mover has walked");
    watch("ff_mover_blocked", mv([](const Mover& m) { return m.blockedTicks; }), "ticks the ff_demo mover stood in a closed tile (0 expected)");
    watch("ff_mover_bad_moves", mv([](const Mover& m) { return m.badMoves; }),
          "tile changes of the ff_demo mover the field forbids: cliffs climbed, corners cut (0 expected)");
    console().addCommand("ff_demo", "ff_demo [size]: a demo terrain (size x size tiles, default 24) into the flow fields, the field 'demo' "
                                    "toward its far corner and a mover walking there (ff_mover_* watches)",
                         [](const Console::Args& a, std::string& out) {
        if (!g_demo) return;
        int size = 24;
        try {
            if (a.size() > 1) size = std::stoi(a[1]);
        } catch (const std::exception&) { out = "usage: ff_demo [size]"; return; }
        g_demo->start(size);
        out = std::format("flow field demo: {0} x {0} tiles, building", std::max(size, 16));
    });
}

void FlowDemo::detach() {
    if (!attached_) return;
    attached_ = false;
    if (g_demo != this) return;
    for (const char* name : kWatches) unwatch(name);
    g_demo = nullptr;
}

void FlowDemo::start(int size) {
    flow_->setTerrain(demoTerrain(size));
    flow_->setTarget(kField, demoGoal(size));
    mover_ = {};
    mover_.active = true;
    mover_.pos = demoStart(size);
    mover_.goal = demoGoal(size);
    if (registry_) {
        mover_.entity = registry_->create();
        registry_->add<Transform>(mover_.entity, Transform{mover_.pos});
    }
}

void FlowDemo::tick(float dt) {
    Mover& m = mover_;
    if (!m.active || m.arrived) return;
    const Field* f = flow_->field(kField);
    const CostMap* map = flow_->map();
    if (!f || !map || f->width != map->width || f->height != map->height) return; // still building
    const FieldSettings settings; // the demo field's
    const float dist = flatDistance(m.pos, m.goal);
    if (dist < 0.15f) {
        m.arrived = true;
        return;
    }
    ++m.ticks;
    const float speed = speed_ ? std::max(speed_->asFloat(), 0.0f) : 3.0f;
    const float stepLen = std::min(speed * dt, dist);
    const glm::ivec2 here = map->tileAt(m.pos.x, m.pos.z);
    glm::vec3 heading;
    if (here == map->tileAt(m.goal.x, m.goal.z)) {
        heading = glm::vec3(m.goal.x - m.pos.x, 0.0f, m.goal.z - m.pos.z) / dist;
    } else {
        heading = f->smoothAt(m.pos.x, m.pos.z);
        const glm::vec3 ahead = m.pos + heading * stepLen;
        if (!allowedMove(*map, here, map->tileAt(ahead.x, ahead.z), settings)) heading = f->vectorAt(m.pos.x, m.pos.z);
    }
    if (heading == glm::vec3(0.0f)) return; // no way from here
    const glm::vec3 next = m.pos + heading * stepLen;
    const glm::ivec2 there = map->tileAt(next.x, next.z);
    if (!allowedMove(*map, here, there, settings)) ++m.badMoves;
    m.pos = {next.x, map->heightAt(next.x, next.z), next.z};
    if (!map->inside(there.x, there.y) || !map->passable(map->index(there.x, there.y))) ++m.blockedTicks;
    if (registry_ && m.entity != kNoEntity)
        if (Transform* t = registry_->get<Transform>(m.entity)) t->position = m.pos;
}

} // namespace dangine::flowfield
