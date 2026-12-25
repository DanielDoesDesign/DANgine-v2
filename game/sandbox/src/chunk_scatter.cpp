#include "chunk_scatter.h"

#include "game_context.h"
#include "prefabs.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <map>
#include <random>

using nlohmann::json;
using namespace dangine;

namespace {

constexpr float kSpotStep = 2.0f;    // lattice that measures how much of an area the layout allows
constexpr float kPathClear = 3.5f;   // metres kept clear either side of a track
constexpr int kTriesPerItem = 60;

float distanceToPath(const std::vector<glm::vec2>& path, glm::vec2 p) {
    float best = 1e30f;
    for (std::size_t i = 0; i + 1 < path.size(); ++i) {
        const glm::vec2 a = path[i], b = path[i + 1], ab = b - a;
        const float t = std::clamp(glm::dot(p - a, ab) / std::max(glm::dot(ab, ab), 1e-6f), 0.0f, 1.0f);
        best = std::min(best, glm::length(p - (a + ab * t)));
    }
    return best;
}

// True when the level's layout lets `e` stand at `p`: off the tracks, in its biome, clear of plots and placed
// entities. (Spacing from other scatter and the ground's slope are checked by the caller.)
bool layoutAllows(const ScatterRules& rules, const dangine::BiomeMap& biomes, const ScatterEntry& e, glm::vec2 p) {
    if (e.biome >= 0 && biomes.at(p) != e.biome) return false; // cheapest first: most spots fail here
    for (const glm::vec2& q : rules.plots) if (glm::length(p - q) < e.clearance) return false;
    for (const glm::vec2& q : rules.placed) if (glm::length(p - q) < e.spacing) return false;
    return distanceToPaths(rules.paths, p) >= kPathClear;
}

// Lattice spots in [lo, hi) that the layout allows for `e`. Spots are world-aligned, so chunks split an
// area's spots exactly.
int allowedSpots(const ScatterRules& rules, const dangine::BiomeMap& biomes, const ScatterEntry& e, glm::vec2 lo, glm::vec2 hi) {
    int n = 0;
    for (int j = static_cast<int>(std::ceil(lo.y / kSpotStep - 0.5f));; ++j) {
        const float z = (static_cast<float>(j) + 0.5f) * kSpotStep;
        if (z >= hi.y) break;
        if (z < lo.y) continue;
        for (int i = static_cast<int>(std::ceil(lo.x / kSpotStep - 0.5f));; ++i) {
            const float x = (static_cast<float>(i) + 0.5f) * kSpotStep;
            if (x >= hi.x) break;
            if (x >= lo.x && layoutAllows(rules, biomes, e, {x, z})) ++n;
        }
    }
    return n;
}

// One placed item, before it becomes a ScatterItem.
struct Placed {
    glm::vec2 p;
    float yawDeg;
    int entry;
};
using ChunkCache = std::map<dangine::ChunkKey, std::vector<Placed>>;

// The chunk's square: [lo, hi) in x and z. Neighbours compute their shared edge the same way.
void chunkSquare(const ScatterRules& rules, dangine::ChunkKey key, glm::vec2& lo, glm::vec2& hi) {
    const float s = dangine::chunkSize(rules.cellSize);
    lo = {static_cast<float>(key.cx) * s, static_cast<float>(key.cz) * s};
    hi = {static_cast<float>(key.cx + 1) * s, static_cast<float>(key.cz + 1) * s};
}

// Chunks scatter in four phases by (cx, cz) parity; a chunk keeps its spacing from its earlier-phase
// neighbours' items, which never depend on it. So a chunk's items depend only on the chunks within three
// of it, never on which loaded first.
int phase(dangine::ChunkKey k) { return (k.cx & 1) + 2 * (k.cz & 1); }

// Chunk `key`'s items (memoised in `cache`). Each entry places its share of `count` (by the allowed spots
// in the chunk) at random allowed points off cliffs and peaks, kept `spacing` from the chunk's earlier
// items and its earlier-phase neighbours' (props from props, monsters from monsters). The random numbers
// come from (seed, cx, cz, entry) alone.
const std::vector<Placed>& chunkItems(const ScatterRules& rules, const dangine::BiomeMap& biomes, dangine::ChunkKey key, const Heightfield& ground,
                                      ChunkCache& cache) {
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    glm::vec2 c0, c1;
    chunkSquare(rules, key, c0, c1);
    std::vector<Placed> out;
    for (int dz = -1; dz <= 1; ++dz) { // start from the earlier-phase neighbours' items near this chunk
        for (int dx = -1; dx <= 1; ++dx) {
            const dangine::ChunkKey n{key.cx + dx, key.cz + dz};
            if (phase(n) >= phase(key)) continue;
            for (const Placed& q : chunkItems(rules, biomes, n, ground, cache)) {
                if (glm::length(q.p - glm::clamp(q.p, c0, c1)) < rules.maxSpacing) out.push_back(q);
            }
        }
    }
    const std::size_t blockers = out.size();
    for (std::size_t i = 0; i < rules.entries.size(); ++i) {
        const ScatterEntry& e = rules.entries[i];
        const glm::vec2 lo = glm::max(e.lo, c0), hi = glm::min(e.hi, c1);
        const auto found = e.chunkSpots.find(key);
        if (found == e.chunkSpots.end()) continue;
        const int spots = found->second;
        std::seed_seq seq{rules.seed, static_cast<std::uint32_t>(key.cx), static_cast<std::uint32_t>(key.cz), static_cast<std::uint32_t>(i)};
        std::mt19937 rng(seq);
        const float share = static_cast<float>(e.count) * static_cast<float>(spots) / static_cast<float>(e.validSpots);
        const int want = static_cast<int>(std::floor(share + std::uniform_real_distribution<float>(0.0f, 1.0f)(rng)));
        std::uniform_real_distribution<float> ux(lo.x, hi.x), uz(lo.y, hi.y), yaw(0.0f, 360.0f);
        const auto crowded = [&](glm::vec2 p) {
            return std::any_of(out.begin(), out.end(), [&](const Placed& q) {
                return rules.entries[static_cast<std::size_t>(q.entry)].monster == e.monster && glm::length(p - q.p) < e.spacing;
            });
        };
        int placed = 0;
        for (int tries = 0; placed < want && tries < want * kTriesPerItem; ++tries) {
            const glm::vec2 p(ux(rng), uz(rng));
            if (!layoutAllows(rules, biomes, e, p)) continue;
            const float h = ground.heightAt(p.x, p.y);
            const float slope = std::max(std::abs(ground.heightAt(p.x + 1.0f, p.y) - h), std::abs(ground.heightAt(p.x, p.y + 1.0f) - h));
            if (slope > 0.8f || h > rules.snowLine - 2.0f) continue; // cliffs and peaks stay bare
            if (crowded(p)) continue;
            out.push_back({p, yaw(rng), static_cast<int>(i)});
            ++placed;
        }
    }
    out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(blockers)); // keep only this chunk's own
    return cache[key] = std::move(out);
}

void appendItems(const ScatterRules& rules, const Heightfield& ground, const std::vector<Placed>& placed, std::vector<ScatterItem>& out) {
    for (const Placed& x : placed) {
        out.push_back({rules.entries[static_cast<std::size_t>(x.entry)].type, {x.p.x, ground.heightAt(x.p.x, x.p.y), x.p.y}, x.yawDeg});
    }
}

} // namespace

std::vector<std::vector<glm::vec2>> levelPaths(const json& level) {
    std::vector<std::vector<glm::vec2>> paths;
    const auto read = [&](const json& list) {
        auto& path = paths.emplace_back();
        for (const json& p : list) path.emplace_back(p[0].get<float>(), p[1].get<float>());
    };
    if (level.contains("path")) read(level["path"]);
    for (const json& p : level.value("paths", json::array())) read(p);
    return paths;
}

float distanceToPaths(const std::vector<std::vector<glm::vec2>>& paths, glm::vec2 p) {
    float best = 1e30f;
    for (const auto& path : paths) best = std::min(best, distanceToPath(path, p));
    return best;
}

ScatterRules scatterRules(const json& level, const dangine::BiomeMap& biomes, const std::function<bool(const std::string&)>& isMonster) {
    ScatterRules rules;
    const json& t = level.at("terrain");
    rules.cellSize = t.value("cellSize", 2.0f);
    rules.seed = t.value("seed", 1u);
    rules.size = static_cast<float>(t.value("size", 128)) * rules.cellSize;
    rules.snowLine = t.value("snowLine", 1e9f);
    rules.paths = levelPaths(level);
    for (const json& f : level.value("flatten", json::array())) rules.plots.emplace_back(f["pos"][0].get<float>(), f["pos"][1].get<float>());
    for (const json& e : level.value("entities", json::array())) rules.placed.emplace_back(e["pos"][0].get<float>(), e["pos"][1].get<float>());
    const float wallInset = level.value("border", json::object()).value("wall", 0.0f);
    const float margin = std::max(6.0f, wallInset + 3.0f), size = rules.size;
    for (const json& sc : level.value("scatter", json::array())) {
        ScatterEntry& e = rules.entries.emplace_back();
        e.type = sc["type"].get<std::string>();
        e.monster = isMonster(e.type);
        e.count = sc.value("count", 10);
        e.spacing = sc.value("spacing", 3.0f);
        e.clearance = sc.value("clearance", 14.0f);
        glm::vec2 near(size * 0.5f), range(size * 0.5f - margin);
        if (sc.contains("biome")) { // only inside that region (sampled around its seed)
            for (std::size_t b = 0; b < biomes.biomes.size(); ++b) {
                if (biomes.biomes[b].name == sc["biome"].get<std::string>()) e.biome = static_cast<int>(b);
            }
            if (e.biome < 0) log::warn("sandbox: scatter: no biome '{}'", sc["biome"].get<std::string>());
            else near = biomes.biomes[static_cast<std::size_t>(e.biome)].centre, range = glm::vec2(sc.value("radius", 60.0f));
        }
        if (sc.contains("near")) {
            near = {sc["near"][0].get<float>(), sc["near"][1].get<float>()};
            range = glm::vec2(sc.value("radius", 20.0f));
        }
        e.lo = glm::max(near - range, glm::vec2(margin));
        e.hi = glm::min(near + range, glm::vec2(size - margin));
        if (e.lo.x < e.hi.x && e.lo.y < e.hi.y) { // count the allowed spots chunk by chunk
            const dangine::ChunkKey k0 = dangine::chunkOf(e.lo.x, e.lo.y, rules.cellSize), k1 = dangine::chunkOf(e.hi.x, e.hi.y, rules.cellSize);
            for (int cz = k0.cz; cz <= k1.cz; ++cz) {
                for (int cx = k0.cx; cx <= k1.cx; ++cx) {
                    glm::vec2 c0, c1;
                    chunkSquare(rules, {cx, cz}, c0, c1);
                    const int n = allowedSpots(rules, biomes, e, glm::max(e.lo, c0), glm::min(e.hi, c1));
                    if (n > 0) e.chunkSpots[{cx, cz}] = n, e.validSpots += n;
                }
            }
        }
        rules.maxSpacing = std::max(rules.maxSpacing, e.spacing);
    }
    return rules;
}

std::vector<ScatterItem> scatterChunk(const ScatterRules& rules, const dangine::BiomeMap& biomes, dangine::ChunkKey key, const Heightfield& ground) {
    ChunkCache cache;
    std::vector<ScatterItem> out;
    appendItems(rules, ground, chunkItems(rules, biomes, key, ground, cache), out);
    return out;
}

std::vector<ScatterItem> scatterLevel(const ScatterRules& rules, const dangine::BiomeMap& biomes, const Heightfield& ground) {
    const int n = static_cast<int>(std::ceil(rules.size / dangine::chunkSize(rules.cellSize)));
    ChunkCache cache; // each chunk once
    std::vector<ScatterItem> out;
    for (int cz = 0; cz < n; ++cz)
        for (int cx = 0; cx < n; ++cx) appendItems(rules, ground, chunkItems(rules, biomes, {cx, cz}, ground, cache), out);
    return out;
}

bool isMonsterPrefab(GameContext& ctx, const std::string& type) {
    const Entity probe = ctx.scene.prefabs.create(type, glm::vec3(0.0f));
    if (probe == kNoEntity) return false;
    const bool monster = ctx.scene.registry.has<Brain>(probe);
    ctx.scene.registry.destroy(probe);
    return monster;
}

std::vector<Entity> spawnScatter(GameContext& ctx, const std::vector<ScatterItem>& items) {
    std::vector<Entity> spawned;
    spawned.reserve(items.size());
    for (const ScatterItem& it : items) {
        if (const Entity e = ctx.scene.prefabs.create(it.type, it.position, it.yawDeg); e != kNoEntity) spawned.push_back(e);
    }
    levelMonsters(ctx); // their level is the danger where they stand
    return spawned;
}

void despawnScatter(GameContext& ctx, const std::vector<Entity>& spawned) {
    for (const Entity e : spawned) {
        if (!ctx.scene.registry.alive(e)) continue;
        if (const dangine::ModelVisual* m = ctx.scene.registry.get<dangine::ModelVisual>(e)) {
            for (const MeshHandle h : m->baked) ctx.scene.renderer->destroyMesh(h);
        }
        ctx.scene.registry.destroy(e);
    }
}
