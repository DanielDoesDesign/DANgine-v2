#include <dangine/flowfield/flow_fields.h>

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/debug_draw.h> // labels
#include <dangine/draw.h>
#include <dangine/devtools.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <chrono>
#include <exception>
#include <format>
#include <initializer_list>

namespace dangine::flowfield {
namespace {

FlowFields* g_attached = nullptr; // what the ff_* watches and commands read

CVar* g_debug = nullptr;
CVar* g_debugField = nullptr;
CVar* g_debugRadius = nullptr;

struct Probe {
    glm::vec3 vec{0.0f};
    float effort = -1.0f;
} g_probe;

constexpr std::initializer_list<const char*> kWatches = {
    "ff_fields", "ff_building", "ff_builds", "ff_build_ms", "ff_build_ms_max", "ff_build_ticks", "ff_commit_ms",
    "ff_commit_ms_max", "ff_submit_ms_max", "ff_map_w", "ff_map_h", "ff_map_ms", "ff_reached", "ff_probe_x", "ff_probe_z", "ff_probe_effort",
    "ff_debug_arrows"};

using Clock = std::chrono::steady_clock;
float msSince(Clock::time_point t0) { return std::chrono::duration<float, std::milli>(Clock::now() - t0).count(); }

} // namespace

FlowFields::FlowFields(JobSystem& jobs) : jobs_(&jobs) {}

FlowFields::~FlowFields() {
    cancel(mapJob_, mapStop_);
    for (auto& [name, e] : fields_) cancel(e.job, e.stop);
    detach();
}

void FlowFields::cancel(Job& job, std::shared_ptr<std::atomic<bool>>& stop) {
    if (stop) stop->store(true);
    if (job) job.cancel();
    job = Job();
    stop.reset();
}

// ---- terrain and modifier fields ----

void FlowFields::setTerrain(const TerrainSource& source, float tileSize, glm::vec2 origin) {
    setTerrain(HeightGrid::copyOf(source), tileSize, origin);
}

void FlowFields::setTerrain(HeightGrid grid, float tileSize, glm::vec2 origin) {
    setTerrain(std::make_shared<const HeightGrid>(std::move(grid)), tileSize, origin);
}

void FlowFields::setTerrain(std::shared_ptr<const TerrainSource> source, float tileSize, glm::vec2 origin) {
    if (!source) return;
    size_ = source->size();
    for (ModField& m : mods_) m.resize(size_.x, size_.y);
    submitMap(std::move(source), tileSize, origin);
}

void FlowFields::submitMap(std::shared_ptr<const TerrainSource> grid, float tileSize, glm::vec2 origin) {
    const auto t0 = Clock::now();
    cancel(mapJob_, mapStop_);
    for (auto& [name, e] : fields_) cancel(e.job, e.stop); // they would search the old map
    const std::uint64_t gen = ++mapGeneration_;
    struct Built {
        std::shared_ptr<const CostMap> map;
        float ms = 0.0f;
    };
    mapJob_ = jobs_->submit(
        0.0f,
        [grid, tileSize, origin] {
            const auto t0 = Clock::now();
            Built b;
            b.map = std::make_shared<const CostMap>(CostMap::build(*grid, tileSize, origin));
            b.ms = msSince(t0);
            return b;
        },
        [this, gen](Built& b) {
            if (gen != mapGeneration_) return;
            const auto t0 = Clock::now();
            map_ = std::move(b.map);
            stats_.mapBuildMs = b.ms;
            ++stats_.mapBuilds;
            mapJob_ = Job();
            mapStop_.reset();
            for (auto& [name, e] : fields_) submitField(name, e);
            const float ms = msSince(t0);
            stats_.lastCommitMs = ms;
            stats_.maxCommitMs = std::max(stats_.maxCommitMs, ms);
        });
    stats_.maxSubmitMs = std::max(stats_.maxSubmitMs, msSince(t0));
}

ModField& FlowFields::modField(const std::string& name, bool blocking) {
    if (ModField* m = findModField(name)) return *m;
    mods_.emplace_back(name, size_.x, size_.y, blocking);
    return mods_.back();
}

ModField* FlowFields::findModField(const std::string& name) {
    for (ModField& m : mods_)
        if (m.name == name) return &m;
    return nullptr;
}

void FlowFields::rebuild() {
    for (auto& [name, e] : fields_) submitField(name, e);
}

// ---- fields ----

void FlowFields::setTarget(const std::string& name, const glm::vec3& target, const FieldSettings& settings) {
    setTargets(name, {target}, settings);
}

void FlowFields::setTargets(const std::string& name, std::vector<glm::vec3> targets, const FieldSettings& settings) {
    Entry& e = fields_[name];
    e.targets = std::move(targets);
    e.settings = settings;
    submitField(name, e);
}

void FlowFields::remove(const std::string& name) {
    auto it = fields_.find(name);
    if (it == fields_.end()) return;
    cancel(it->second.job, it->second.stop);
    fields_.erase(it);
}

void FlowFields::clear() {
    for (auto& [name, e] : fields_) cancel(e.job, e.stop);
    fields_.clear();
}

void FlowFields::submitField(const std::string& name, Entry& e) {
    const auto t0 = Clock::now();
    cancel(e.job, e.stop);
    const std::uint64_t gen = ++e.generation;
    if (!map_ || mapJob_) return; // built when the map lands
    std::vector<glm::ivec2> tiles;
    for (const glm::vec3& t : e.targets) tiles.push_back(map_->tileAt(t.x, t.z));
    auto stop = std::make_shared<std::atomic<bool>>(false);
    e.stop = stop;
    struct Built {
        Field field;
        float ms = 0.0f;
    };
    const std::uint64_t submitTick = ticks_;
    e.job = jobs_->submit(
        1.0f,
        [map = map_, tiles = std::move(tiles), settings = e.settings, mods = mods_, stop] {
            const auto t0 = Clock::now();
            Built b{computeField(*map, tiles, settings, mods, stop.get()), 0.0f};
            b.ms = msSince(t0);
            return b;
        },
        [this, name, gen, submitTick](Built& b) {
            auto it = fields_.find(name);
            if (it == fields_.end() || it->second.generation != gen || !b.field.complete) return;
            const auto t0 = Clock::now();
            Entry& entry = it->second;
            entry.built = std::make_shared<const Field>(std::move(b.field));
            entry.job = Job();
            entry.stop.reset();
            ++stats_.builds;
            stats_.lastBuildMs = b.ms;
            stats_.maxBuildMs = std::max(stats_.maxBuildMs, b.ms);
            stats_.lastBuildTicks = static_cast<int>(ticks_ - submitTick);
            stats_.lastReached = entry.built->reached;
            const float ms = msSince(t0);
            stats_.lastCommitMs = ms;
            stats_.maxCommitMs = std::max(stats_.maxCommitMs, ms);
        });
    stats_.maxSubmitMs = std::max(stats_.maxSubmitMs, msSince(t0));
}

const Field* FlowFields::field(const std::string& name) const {
    auto it = fields_.find(name);
    return it == fields_.end() ? nullptr : it->second.built.get();
}

std::vector<std::string> FlowFields::names() const {
    std::vector<std::string> out;
    for (const auto& [name, e] : fields_) out.push_back(name);
    return out;
}

glm::vec3 FlowFields::vectorAt(const std::string& name, const glm::vec3& pos) const {
    const Field* f = field(name);
    return f ? f->vectorAt(pos.x, pos.z) : glm::vec3(0.0f);
}

glm::vec3 FlowFields::smoothAt(const std::string& name, const glm::vec3& pos) const {
    const Field* f = field(name);
    return f ? f->smoothAt(pos.x, pos.z) : glm::vec3(0.0f);
}

glm::vec3 FlowFields::stepAt(const std::string& name, TileStep& step, const glm::vec3& pos) const {
    const Field* f = field(name);
    if (!f || !map_ || f->width != map_->width || f->height != map_->height) return glm::vec3(0.0f);
    const CostMap& m = *map_;
    const auto open = [&](glm::ivec2 t) {
        return m.inside(t.x, t.y) && m.passable(m.index(t.x, t.y)) && f->effort[static_cast<size_t>(m.index(t.x, t.y))] < kUnreached;
    };
    const auto centreOf = [&](glm::ivec2 t) { return m.centre(m.index(t.x, t.y)); };
    constexpr float kPad = 0.1f; // navigation_flowfield.gd's PAD
    if (step.next.x >= 0) {
        const glm::vec3 c = centreOf(step.next);
        const float inner = (0.5f - kPad) * m.tileSize, dx = std::abs(pos.x - c.x), dz = std::abs(pos.z - c.z);
        if (dx <= inner && dz <= inner) step.current = step.next, step.next = glm::ivec2(-1); // reached
        else if (std::max(dx, dz) > 2.5f * m.tileSize) step = {};                           // strayed (a chase): find the field again
    }
    if (step.next.x < 0 && (step.current.x < 0 || !open(step.current))) { // _seek_free_tile: the nearest open tile
        step.current = glm::ivec2(-1);
        const glm::ivec2 at = m.tileAt(pos.x, pos.z);
        float best = 1e30f;
        for (int r = 0; r <= 4 && best == 1e30f; ++r)
            for (int z = at.y - r; z <= at.y + r; ++z)
                for (int x = at.x - r; x <= at.x + r; ++x) {
                    if (std::max(std::abs(x - at.x), std::abs(z - at.y)) != r || !open({x, z})) continue;
                    const glm::vec3 c = centreOf({x, z});
                    const float d = (c.x - pos.x) * (c.x - pos.x) + (c.z - pos.z) * (c.z - pos.z);
                    if (d < best) best = d, step.next = {x, z};
                }
    }
    if (step.next.x < 0 && step.current.x >= 0) { // _decide_next_tile
        const int i = m.index(step.current.x, step.current.y);
        if (f->effort[static_cast<size_t>(i)] == 0.0f) return glm::vec3(0.0f); // on the target
        const glm::vec2 d = f->dir[static_cast<size_t>(i)];
        const glm::ivec2 fwd(d.x > 1e-3f ? 1 : d.x < -1e-3f ? -1 : 0, d.y > 1e-3f ? 1 : d.y < -1e-3f ? -1 : 0);
        if (fwd == glm::ivec2(0)) return glm::vec3(0.0f);
        const glm::ivec2 l(-fwd.y, fwd.x), r(fwd.y, -fwd.x), b = -fwd;
        for (const glm::ivec2 o : {fwd, fwd + l, fwd + r, l, b + l, b, b + r, r}) {
            const glm::ivec2 o1(std::clamp(o.x, -1, 1), std::clamp(o.y, -1, 1));
            if (open(step.current + o1)) {
                step.next = step.current + o1;
                break;
            }
        }
    }
    if (step.next.x < 0) return glm::vec3(0.0f);
    glm::vec3 to = centreOf(step.next) - pos;
    to.y = 0.0f;
    const float len = glm::length(to);
    return len > 1e-4f ? to / len : glm::vec3(0.0f);
}

bool FlowFields::building() const {
    if (mapJob_ && !mapJob_.finished()) return true;
    for (const auto& [name, e] : fields_)
        if (e.job && !e.job.finished()) return true;
    return false;
}

void FlowFields::tick() { ++ticks_; }

void FlowFields::flush() {
    // A map commit submits the fields, so flush until nothing is left in flight.
    for (int i = 0; i < 4 && building(); ++i) jobs_->flush();
}

// ---- the debug view ----

void FlowFields::drawDebug(const glm::vec3& around) const {
    debugArrows_ = 0;
    if (!g_debug || g_debug->asInt() <= 0 || !map_) return;
    const Field* f = nullptr;
    const std::string wanted = g_debugField ? g_debugField->value : std::string();
    if (!wanted.empty()) f = field(wanted);
    else
        for (const auto& [name, e] : fields_)
            if (e.built) { f = e.built.get(); break; }
    const CostMap& m = *map_;
    const glm::ivec2 c = m.tileAt(around.x, around.z);
    const int r = std::max(1, g_debugRadius ? g_debugRadius->asInt() : 12);
    const bool text = g_debug->asInt() >= 2;
    const glm::vec4 closed(0.9f, 0.2f, 0.2f, 1.0f), target(1.0f, 0.9f, 0.2f, 1.0f), unreached(0.5f, 0.5f, 0.55f, 1.0f);
    for (int z = std::max(0, c.y - r); z <= std::min(m.height - 1, c.y + r); ++z) {
        for (int x = std::max(0, c.x - r); x <= std::min(m.width - 1, c.x + r); ++x) {
            const int i = m.index(x, z);
            const glm::vec3 p = m.centre(i) + glm::vec3(0.0f, 0.05f, 0.0f);
            if (!m.passable(i)) {
                draw::flatCross(p, 0.15f * m.tileSize, {closed});
                continue;
            }
            if (!f || f->width != m.width || f->height != m.height) continue;
            const float e = f->effort[static_cast<size_t>(i)];
            if (e == 0.0f) {
                draw::rect(p, glm::vec2(0.3f * m.tileSize), {target});
            } else if (e == kUnreached) {
                draw::flatCross(p, 0.08f * m.tileSize, {unreached});
            } else {
                const float t = f->highestEffort > 0.0f ? glm::clamp(e / f->highestEffort, 0.0f, 1.0f) : 0.0f;
                const glm::vec4 col(t, 1.0f - t, 0.2f, 1.0f); // green near the target, red far
                const glm::vec2 d = f->dir[static_cast<size_t>(i)];
                const glm::vec3 half = glm::vec3(d.x, 0.0f, d.y) * (0.35f * m.tileSize);
                draw::flatArrow(p - half, p + half, {col}); // flat on the tile: 3 lines
                ++debugArrows_;
            }
            if (text && e < kUnreached) debug::text(p + glm::vec3(0.0f, 0.25f, 0.0f), std::format("{:.1f}", e), glm::vec4(1.0f));
        }
    }
}

// ---- cvars, watches, commands ----

void FlowFields::attach() {
    if (attached_ && g_attached == this) return;
    g_attached = this;
    attached_ = true;
    CVarRegistry& r = cvars();
    g_debug = r.add("ff_debug", "0", "flow field debug view: 0 off, 1 arrows (green near the target, red far), targets and closed tiles, 2 also the effort as text");
    g_debugField = r.add("ff_debug_field", "", "flow field the debug view shows (empty: the first built)");
    g_debugRadius = r.add("ff_debug_radius", "12", "flow field debug view: tiles drawn around the player");

    const auto ff = [](auto get) {
        return [get]() -> double { return g_attached ? static_cast<double>(get(*g_attached)) : 0.0; };
    };
    watch("ff_fields", ff([](FlowFields& f) {
              return std::count_if(f.fields_.begin(), f.fields_.end(), [](const auto& kv) { return kv.second.built != nullptr; });
          }), "flow fields built (with a finished field to answer from)");
    watch("ff_building", ff([](FlowFields& f) { return f.building() ? 1 : 0; }), "a flow field or its cost map is building on a worker");
    watch("ff_builds", ff([](FlowFields& f) { return f.stats_.builds; }), "flow field builds committed since start");
    watch("ff_build_ms", ff([](FlowFields& f) { return f.stats_.lastBuildMs; }), "worker time of the last flow field build (the search), ms");
    watch("ff_build_ms_max", ff([](FlowFields& f) { return f.stats_.maxBuildMs; }), "slowest flow field build, ms");
    watch("ff_build_ticks", ff([](FlowFields& f) { return f.stats_.lastBuildTicks; }),
          "fixed ticks the main thread ran while the last flow field build was in flight (>0: it never waited)");
    watch("ff_commit_ms", ff([](FlowFields& f) { return f.stats_.lastCommitMs; }), "main-thread time of the last flow field commit, ms");
    watch("ff_commit_ms_max", ff([](FlowFields& f) { return f.stats_.maxCommitMs; }), "slowest flow field commit on the main thread, ms");
    watch("ff_submit_ms_max", ff([](FlowFields& f) { return f.stats_.maxSubmitMs; }),
          "longest main-thread time handing a flow field build to the workers (copies), ms");
    watch("ff_map_w", ff([](FlowFields& f) { return f.map_ ? f.map_->width : 0; }), "flow field cost map width, tiles");
    watch("ff_map_h", ff([](FlowFields& f) { return f.map_ ? f.map_->height : 0; }), "flow field cost map height, tiles");
    watch("ff_map_ms", ff([](FlowFields& f) { return f.stats_.mapBuildMs; }), "worker time of the last cost map build, ms");
    watch("ff_reached", ff([](FlowFields& f) { return f.stats_.lastReached; }), "tiles the last flow field build reached");
    watch("ff_probe_x", [] { return static_cast<double>(g_probe.vec.x); }, "ff_probe: smoothed heading x");
    watch("ff_probe_z", [] { return static_cast<double>(g_probe.vec.z); }, "ff_probe: smoothed heading z");
    watch("ff_probe_effort", [] { return static_cast<double>(g_probe.effort); }, "ff_probe: effort to the target (-1 unreached)");
    watch("ff_debug_arrows", ff([](FlowFields& f) { return f.debugArrows_; }), "arrows the flow field debug view drew last frame");

    console().addCommand("ff_target", "ff_target name x z [climb_limit]: a flow field toward world (x, z), built on a worker",
                         [](const Console::Args& a, std::string& out) {
        if (!g_attached || a.size() < 4) { out = "usage: ff_target name x z [climb_limit]"; return; }
        try {
            FieldSettings s;
            if (a.size() > 4) s.climbLimit = std::stof(a[4]);
            g_attached->setTarget(a[1], {std::stof(a[2]), 0.0f, std::stof(a[3])}, s);
            out = std::format("building flow field '{}'", a[1]);
        } catch (const std::exception&) { out = "usage: ff_target name x z [climb_limit] (numbers)"; }
    });
    console().addCommand("ff_remove", "ff_remove name: drops a flow field", [](const Console::Args& a, std::string& out) {
        if (!g_attached || a.size() < 2) { out = "usage: ff_remove name"; return; }
        g_attached->remove(a[1]);
    });
    console().addCommand("ff_rebuild", "rebuilds every flow field (after editing modifier fields)", [](const Console::Args&, std::string& out) {
        if (g_attached) g_attached->rebuild();
        out = "rebuilding";
    });
    console().addCommand("ff_list", "lists the flow fields: name, reached tiles, highest effort", [](const Console::Args&, std::string& out) {
        if (!g_attached) return;
        for (const std::string& n : g_attached->names()) {
            const Field* f = g_attached->field(n);
            out += f ? std::format("{}: {} tiles reached, highest effort {:.1f}\n", n, f->reached, f->highestEffort) : std::format("{}: building\n", n);
        }
        if (out.empty()) out = "no flow fields";
    });
    console().addCommand("ff_probe", "ff_probe x z [name]: the flow field's smoothed heading and effort at world (x, z) (ff_probe_* watches)",
                         [](const Console::Args& a, std::string& out) {
        if (!g_attached || a.size() < 3) { out = "usage: ff_probe x z [name]"; return; }
        try {
            const float x = std::stof(a[1]), z = std::stof(a[2]);
            std::string name = a.size() > 3 ? a[3] : std::string();
            if (name.empty() && !g_attached->fields_.empty()) name = g_attached->fields_.begin()->first;
            const Field* f = g_attached->field(name);
            g_probe = {};
            if (f) {
                g_probe.vec = f->smoothAt(x, z);
                const float e = f->effortAt(x, z);
                g_probe.effort = e < kUnreached ? e : -1.0f;
            }
            out = std::format("{}: heading ({:.3f}, {:.3f}), effort {:.2f}", name, g_probe.vec.x, g_probe.vec.z, g_probe.effort);
        } catch (const std::exception&) { out = "usage: ff_probe x z [name] (numbers)"; }
    });
}

void FlowFields::detach() {
    if (!attached_) return;
    attached_ = false;
    if (g_attached != this) return;
    for (const char* name : kWatches) unwatch(name);
    g_attached = nullptr;
}

} // namespace dangine::flowfield
