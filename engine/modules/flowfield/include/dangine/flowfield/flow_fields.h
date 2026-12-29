#pragma once
// FlowFields: a level's flow fields, built off the main thread. One cost map from the level's
// terrain, shared by every field; named modifier fields on it; one field per named target, each
// with its own settings (legs: climb / drop limits and costs, modifier weights). Builds run on the
// job system (jobs.h): the map's and each field's search on a worker, the swap on the main thread
// in the engine's commit pump. Until a field's first build lands, queries return zero vectors; a
// rebuild keeps answering from the previous field until the new one replaces it.
//
//   flowfield::FlowFields flow;            // uses the engine's jobs()
//   flow.attach();                         // ff_* cvars, watches and console commands
//   flow.setTerrain(myTerrainSource);      // copied now, the map builds on a worker
//   flow.modField("danger").set(4, 7, 3.0f);
//   flow.setTarget("base", basePos);       // the field builds on a worker
//   ...fixed tick:  flow.tick();  glm::vec3 heading = flow.smoothAt("base", mob.position);
//   ...render:      flow.drawDebug(playerFeet);   // the ff_debug view
#include <dangine/flowfield/cost_map.h>
#include <dangine/flowfield/field.h>
#include <dangine/flowfield/terrain.h>
#include <dangine/jobs.h>

#include <glm/vec3.hpp>

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace dangine::flowfield {

// A mover's place on a field's tiles (FlowFields::stepAt), kept by the mover (a component): the tile it
// last reached and the neighbour it heads for. (-1, -1): none yet.
struct TileStep {
    glm::ivec2 current{-1};
    glm::ivec2 next{-1};
};

class FlowFields {
public:
    explicit FlowFields(JobSystem& jobs = dangine::jobs());
    ~FlowFields(); // cancels builds in flight; detaches
    FlowFields(const FlowFields&) = delete;
    FlowFields& operator=(const FlowFields&) = delete;

    // The ff_* cvars, watches and console commands read this one (the last attached).
    void attach();
    void detach();

    // New ground: copied now (main thread), the cost map builds on a worker, then every field rebuilds.
    void setTerrain(const TerrainSource& source, float tileSize = 1.0f, glm::vec2 origin = glm::vec2(0.0f));
    void setTerrain(HeightGrid grid, float tileSize = 1.0f, glm::vec2 origin = glm::vec2(0.0f)); // moved in, no copy
    // Read on the worker, no copy: the source must not change until map() is the new map.
    void setTerrain(std::shared_ptr<const TerrainSource> source, float tileSize = 1.0f, glm::vec2 origin = glm::vec2(0.0f));
    const CostMap* map() const { return map_.get(); } // the last built; null until the first

    // A modifier field, created on first use and sized to the terrain. Edit it, then rebuild().
    ModField& modField(const std::string& name, bool blocking = false);
    ModField* findModField(const std::string& name);
    void rebuild(); // every field again (after editing modifier fields or settings)

    // A field toward one world point (or several: the nearest wins). Replaces a field of that name.
    void setTarget(const std::string& name, const glm::vec3& target, const FieldSettings& settings = {});
    void setTargets(const std::string& name, std::vector<glm::vec3> targets, const FieldSettings& settings = {});
    void remove(const std::string& name);
    void clear(); // every field (the map and modifier fields stay)

    const Field* field(const std::string& name) const; // the last finished build; null until the first
    std::vector<std::string> names() const;
    glm::vec3 vectorAt(const std::string& name, const glm::vec3& pos) const; // zero if no such field yet
    glm::vec3 smoothAt(const std::string& name, const glm::vec3& pos) const;
    // Tile by tile (Squadfare's NavigationFlowField): the way from `pos` to the centre of the next tile,
    // so a mover keeps to the tiles. Once inside the tile it heads for (0.1 of a tile in from its edge),
    // that becomes its tile and the next is the first open neighbour along the field's direction, in the
    // order forward, forward-left, forward-right, left, back-left, back, back-right, right. Off the
    // field (no tile yet, or strayed over two tiles from its next, as after a chase) it heads for the
    // nearest open tile and carries on from there. Zero on the target's tile or with no field yet.
    glm::vec3 stepAt(const std::string& name, TileStep& step, const glm::vec3& pos) const;

    bool building() const; // a map or field build is in flight
    // Once per fixed tick: counts ticks, so a build's stats say how many the main thread ran meanwhile.
    void tick();
    // Waits for every build and commits it (tests, loading screens). Main thread.
    void flush();
    // The ff_debug view around a point (tiles within ff_debug_radius): arrows coloured by effort,
    // targets, closed tiles; ff_debug 2 adds the effort as text. Call while drawing (debug_draw.h).
    void drawDebug(const glm::vec3& around) const;

    struct Stats {
        int builds = 0;           // field builds committed
        float lastBuildMs = 0.0f; // worker time of the last field build (the search)
        float maxBuildMs = 0.0f;
        int lastBuildTicks = 0;   // ticks the main thread ran while the last field build was in flight
        float lastCommitMs = 0.0f; // main-thread time of the last commit (map or field)
        float maxCommitMs = 0.0f;
        float maxSubmitMs = 0.0f;  // longest main-thread time handing a build to the workers (copies)
        float mapBuildMs = 0.0f;  // worker time of the last cost map build
        int mapBuilds = 0;
        int lastReached = 0;      // tiles reached by the last field build
    };
    const Stats& stats() const { return stats_; }
    std::uint64_t ticks() const { return ticks_; }

private:
    struct Entry {
        std::vector<glm::vec3> targets;
        FieldSettings settings;
        std::shared_ptr<const Field> built;
        std::uint64_t generation = 0;
        Job job;
        std::shared_ptr<std::atomic<bool>> stop;
    };
    void submitMap(std::shared_ptr<const TerrainSource> source, float tileSize, glm::vec2 origin);
    void submitField(const std::string& name, Entry& e);
    static void cancel(Job& job, std::shared_ptr<std::atomic<bool>>& stop);

    JobSystem* jobs_;
    std::shared_ptr<const CostMap> map_;
    glm::ivec2 size_{0}; // the newest terrain's size (the map's, once built)
    std::vector<ModField> mods_;
    std::map<std::string, Entry> fields_;
    Job mapJob_;
    std::shared_ptr<std::atomic<bool>> mapStop_;
    std::uint64_t mapGeneration_ = 0;
    std::uint64_t ticks_ = 0;
    Stats stats_;
    mutable int debugArrows_ = 0; // drawn by the last drawDebug
    bool attached_ = false;
};

} // namespace dangine::flowfield
