#include <dangine/flowfield/field.h>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>

namespace dangine::flowfield {

// ---- ModField ----

ModField::ModField(std::string name_, int w, int h, bool blocking_) : name(std::move(name_)), blocking(blocking_) { resize(w, h); }

void ModField::resize(int w, int h) {
    if (w == width && h == height && values.size() == static_cast<size_t>(w) * static_cast<size_t>(h)) return;
    width = std::max(w, 0);
    height = std::max(h, 0);
    values.assign(static_cast<size_t>(width) * static_cast<size_t>(height), 0.0f);
}

void ModField::set(int x, int z, float v) {
    if (inside(x, z)) values[static_cast<size_t>(z * width + x)] = v;
}

void ModField::add(int x, int z, float v) {
    if (inside(x, z)) values[static_cast<size_t>(z * width + x)] += v;
}

void ModField::clear() { std::fill(values.begin(), values.end(), 0.0f); }

void ModField::fade(float factor) {
    for (float& v : values) v *= factor;
}

float FieldSettings::weightOf(const std::string& name) const {
    for (const auto& [n, w] : weights)
        if (n == name) return w;
    return 1.0f;
}

// ---- moves ----

namespace {

bool stepAllowed(const CostMap& map, int i, int d, const FieldSettings& s) {
    const float st = map.step[static_cast<size_t>(i * kDirCount + d)];
    if (std::isnan(st)) return false;
    return st <= s.climbLimit && -st <= s.dropLimit;
}

int orthoX(int dx) { return dx > 0 ? kEast : kWest; }
int orthoZ(int dz) { return dz > 0 ? kSouth : kNorth; }

} // namespace

float moveCost(const CostMap& map, int from, int d, const FieldSettings& s) {
    if (!stepAllowed(map, from, d, s)) return kUnreached;
    if (diagonal(d)) {
        const glm::ivec2 c = map.coords(from);
        const glm::ivec2 o = kDirOffset[d];
        const int ex = orthoX(o.x), ez = orthoZ(o.y);
        const int a = map.index(c.x + o.x, c.y), b = map.index(c.x, c.y + o.y); // linked() implies both are inside
        if (!stepAllowed(map, from, ex, s) || !stepAllowed(map, a, ez, s)) return kUnreached;
        if (!stepAllowed(map, from, ez, s) || !stepAllowed(map, b, ex, s)) return kUnreached;
    }
    const size_t k = static_cast<size_t>(from * kDirCount + d);
    const float st = map.step[k];
    return map.length[k] + (st > 0.0f ? s.climbCost * st : -s.dropCost * st);
}

// ---- the search ----

Field computeField(const CostMap& map, std::span<const glm::ivec2> targets, const FieldSettings& settings,
                   std::span<const ModField> mods, const std::atomic<bool>* stop) {
    Field f;
    f.width = map.width;
    f.height = map.height;
    f.tileSize = map.tileSize;
    f.origin = map.origin;
    const int n = map.tileCount();
    f.effort.assign(static_cast<size_t>(n), kUnreached);
    f.next.assign(static_cast<size_t>(n), -1);
    f.dir.assign(static_cast<size_t>(n), glm::vec2(0.0f));

    // The modifier fields that count, with their weights.
    struct Layer {
        const ModField* field;
        float weight;
    };
    std::vector<Layer> layers;
    for (const ModField& m : mods) {
        if (m.width != map.width || m.height != map.height) continue;
        const float w = settings.weightOf(m.name);
        if (w > 0.0f) layers.push_back({&m, w});
    }
    std::vector<float> enterCost(static_cast<size_t>(n), 0.0f);
    std::vector<unsigned char> closed(static_cast<size_t>(n), 0); // blocked by a modifier field
    for (const Layer& l : layers) {
        for (int i = 0; i < n; ++i) {
            const float v = l.field->values[static_cast<size_t>(i)];
            if (l.field->blocking) {
                if (v > 0.5f) closed[static_cast<size_t>(i)] = 1;
            } else {
                enterCost[static_cast<size_t>(i)] += l.weight * v;
            }
        }
    }

    using Item = std::pair<float, int>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
    for (const glm::ivec2& t : targets) {
        if (!map.inside(t.x, t.y)) continue;
        const int i = map.index(t.x, t.y);
        if (!map.passable(i) || closed[static_cast<size_t>(i)] || f.effort[static_cast<size_t>(i)] == 0.0f) continue;
        f.effort[static_cast<size_t>(i)] = 0.0f;
        f.targets.push_back(i);
        open.push({0.0f, i});
    }

    int pops = 0;
    while (!open.empty()) {
        if (stop && (++pops & 1023) == 0 && stop->load(std::memory_order_relaxed)) return f; // complete stays false
        const auto [e, c] = open.top();
        open.pop();
        if (e > f.effort[static_cast<size_t>(c)]) continue; // a stale entry
        const glm::ivec2 cc = map.coords(c);
        const float enter = enterCost[static_cast<size_t>(c)];
        for (int d = 0; d < kDirCount; ++d) {
            const int nx = cc.x + kDirOffset[d].x, nz = cc.y + kDirOffset[d].y;
            if (!map.inside(nx, nz)) continue;
            const int ni = map.index(nx, nz);
            if (closed[static_cast<size_t>(ni)]) continue;
            const float move = moveCost(map, ni, opposite(d), settings); // the mover's move: ni into c
            if (move == kUnreached) continue;
            const float ne = e + move + enter;
            if (ne >= f.effort[static_cast<size_t>(ni)] || ne > settings.effortCutoff) continue;
            f.effort[static_cast<size_t>(ni)] = ne;
            f.next[static_cast<size_t>(ni)] = c;
            const glm::vec2 o(static_cast<float>(-kDirOffset[d].x), static_cast<float>(-kDirOffset[d].y));
            f.dir[static_cast<size_t>(ni)] = glm::normalize(o);
            open.push({ne, ni});
        }
    }
    for (int i = 0; i < n; ++i) {
        const float e = f.effort[static_cast<size_t>(i)];
        if (e < kUnreached) {
            ++f.reached;
            f.highestEffort = std::max(f.highestEffort, e);
        }
    }
    f.complete = true;
    return f;
}

// ---- queries ----

glm::ivec2 Field::tileAt(float worldX, float worldZ) const {
    return {static_cast<int>(std::floor((worldX - origin.x) / tileSize)), static_cast<int>(std::floor((worldZ - origin.y) / tileSize))};
}

glm::vec3 Field::vectorAt(float worldX, float worldZ) const {
    const glm::ivec2 t = tileAt(worldX, worldZ);
    if (!inside(t.x, t.y)) return glm::vec3(0.0f);
    const glm::vec2 d = dir[static_cast<size_t>(t.y * width + t.x)];
    return {d.x, 0.0f, d.y};
}

glm::vec3 Field::smoothAt(float worldX, float worldZ) const {
    const float fx = (worldX - origin.x) / tileSize - 0.5f, fz = (worldZ - origin.y) / tileSize - 0.5f;
    const int x0 = static_cast<int>(std::floor(fx)), z0 = static_cast<int>(std::floor(fz));
    const float u = fx - static_cast<float>(x0), v = fz - static_cast<float>(z0);
    glm::vec2 sum(0.0f);
    const auto take = [&](int x, int z, float w) {
        if (inside(x, z)) sum += w * dir[static_cast<size_t>(z * width + x)];
    };
    take(x0, z0, (1.0f - u) * (1.0f - v));
    take(x0 + 1, z0, u * (1.0f - v));
    take(x0, z0 + 1, (1.0f - u) * v);
    take(x0 + 1, z0 + 1, u * v);
    const float len = glm::length(sum);
    if (len < 1e-3f) return vectorAt(worldX, worldZ);
    return {sum.x / len, 0.0f, sum.y / len};
}

float Field::effortAt(float worldX, float worldZ) const {
    const glm::ivec2 t = tileAt(worldX, worldZ);
    if (!inside(t.x, t.y)) return kUnreached;
    return effort[static_cast<size_t>(t.y * width + t.x)];
}

} // namespace dangine::flowfield
