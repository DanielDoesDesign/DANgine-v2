#include "area_stream.h"

#include "player.h"

#include <dangine/jobs.h>

#include <imgui.h>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <format>
#include <memory>

using namespace dangine;

namespace {

// What a streamed area's prepare reads: a copy of the level taken at load, shared by its jobs, so
// a worker never reads a level that is being replaced.
struct AreaSource {
    GridMap map;
    GridLighting lighting;
    AreaGraph graph;
    dangine::SurfaceTextures textures;
};

// A streamed area's CPU side, built on a worker.
struct AreaCpu {
    std::vector<AreaPart> parts;
    MeshData edges;
};

struct Slot {
    enum class State { Unloaded, Pending, Loaded } state = State::Unloaded;
    Job job; // while Pending
};

struct Stream {
    std::function<bool()> instant;
    AreaHook onLoaded, onUnloaded;
    const CVar* enabled = nullptr; // ar_stream
    const CVar* hops = nullptr;    // ar_hops
    bool streaming = false;        // this level streams (else every area is loaded)
    std::uint64_t generation = 0;  // bumped per level: commits of an older one are dropped
    std::shared_ptr<const AreaSource> source;
    std::vector<Slot> slots; // per area
    int area = -1;           // the player's area (the last one it was in)
    int start = -1;          // the area of the level's start
    std::size_t visible = 0; // areas the drawing side saw last frame

    int count(Slot::State st) const {
        return static_cast<int>(std::count_if(slots.begin(), slots.end(), [st](const Slot& s) { return s.state == st; }));
    }
    bool loaded(int a) const { return a >= 0 && a < static_cast<int>(slots.size()) && slots[static_cast<std::size_t>(a)].state == Slot::State::Loaded; }
    int hopLimit() const { return std::max(0, hops ? hops->asInt() : 2); }
};

Stream& stream() {
    static Stream s;
    return s;
}

void append(MeshData& into, const MeshData& m) {
    const auto base = static_cast<std::uint32_t>(into.vertices.size());
    into.vertices.insert(into.vertices.end(), m.vertices.begin(), m.vertices.end());
    for (const std::uint32_t i : m.indices) into.indices.push_back(base + i);
}

// One edges mesh over all the parts together (their seams are not edges).
MeshData edgesOf(const std::vector<AreaPart>& parts) {
    MeshData shape;
    for (const AreaPart& p : parts) append(shape, p.mesh);
    return featureEdges(shape);
}

// Uploads an area's parts as statics; `edges` (if any) goes on the first. `stats`: the level load's
// phases, while loading.
void addStatics(GameContext& ctx, int area, const std::vector<AreaPart>& parts, const MeshData* edges, dangine::LoadStats* stats) {
    Renderer& r = *ctx.scene.renderer;
    const std::size_t first = ctx.scene.world.view.statics.size();
    for (const AreaPart& p : parts) {
        dangine::LevelView::Static s;
        s.mesh = r.createMesh(p.mesh);
        s.bounds = dangine::meshBounds(p.mesh); // frustum culling (main.cpp)
        s.texture = ctx.scene.assets.texture(r, p.texture);
        s.area = area;
        ctx.scene.world.view.statics.push_back(s);
    }
    if (edges && !edges->indices.empty() && ctx.scene.world.view.statics.size() > first) ctx.scene.world.view.statics[first].edges = r.createMesh(*edges);
    if (stats) stats->mark("upload");
}

// Builds and uploads area `a` now (with its own edges), and tells the entities.
void loadNow(GameContext& ctx, int a, dangine::LoadStats* stats) {
    Stream& s = stream();
    const std::vector<AreaPart> parts = buildAreaParts(ctx.scene.world.map, ctx.scene.world.lighting, ctx.scene.world.areas, ctx.scene.world.surfaces, a);
    if (stats) stats->mark("meshes");
    const MeshData edges = edgesOf(parts);
    if (stats) stats->mark("edges");
    addStatics(ctx, a, parts, &edges, stats);
    s.slots[static_cast<std::size_t>(a)].state = Slot::State::Loaded;
    if (s.onLoaded) s.onLoaded(ctx, a);
}

void unload(GameContext& ctx, int a) {
    Stream& s = stream();
    if (s.onUnloaded) s.onUnloaded(ctx, a);
    Renderer& r = *ctx.scene.renderer;
    auto& statics = ctx.scene.world.view.statics;
    for (const dangine::LevelView::Static& st : statics) {
        if (st.area != a || st.block) continue;
        r.destroyMesh(st.mesh);
        if (st.edges) r.destroyMesh(st.edges);
    }
    statics.erase(std::remove_if(statics.begin(), statics.end(), [a](const dangine::LevelView::Static& st) { return st.area == a && !st.block; }),
                  statics.end());
    s.slots[static_cast<std::size_t>(a)].state = Slot::State::Unloaded;
}

void submit(GameContext& ctx, int a, float priority) {
    Stream& s = stream();
    Slot& slot = s.slots[static_cast<std::size_t>(a)];
    slot.state = Slot::State::Pending;
    slot.job = jobs().submit(
        priority,
        [src = s.source, a] {
            AreaCpu cpu;
            cpu.parts = buildAreaParts(src->map, src->lighting, src->graph, src->textures, a);
            cpu.edges = edgesOf(cpu.parts);
            return cpu;
        },
        [&ctx, a, gen = s.generation](AreaCpu& cpu) {
            Stream& s = stream();
            if (s.generation != gen || !(a < static_cast<int>(s.slots.size()))) return;
            Slot& slot = s.slots[static_cast<std::size_t>(a)];
            if (slot.state != Slot::State::Pending) return;
            addStatics(ctx, a, cpu.parts, &cpu.edges, nullptr);
            slot.state = Slot::State::Loaded;
            slot.job = {};
            if (s.onLoaded) s.onLoaded(ctx, a);
        });
}

} // namespace

void registerAreaStream(std::function<bool()> instant) {
    Stream& s = stream();
    s.instant = std::move(instant);
    s.enabled = cvars().add("ar_stream", "1", "dungeons: 1 = areas load and unload around the player, 0 = every area at once (next level load)");
    s.hops = cvars().add("ar_hops", "2", "dungeons: areas within this many portal hops of the player's are loaded (unloaded beyond it + 2)");
    const CVar* scripted = cvars().find("script_active");
    if (scripted && scripted->asBool()) cvars().set("ar_stream", "0"); // scenarios stay instant unless they turn it on
    watch("ar_total", [] { return static_cast<double>(stream().slots.size()); }, "dungeon areas in the level");
    watch("ar_loaded", [] { return static_cast<double>(stream().count(Slot::State::Loaded)); }, "dungeon areas loaded (their meshes in the level)");
    watch("ar_pending", [] { return static_cast<double>(stream().count(Slot::State::Pending)); }, "dungeon areas being built in the background");
    watch("ar_area", [] { return static_cast<double>(stream().area); }, "the dungeon area the player is in (the last one; -1 none)");
    watch("ar_area_loaded", [] { return stream().loaded(stream().area) ? 1.0 : 0.0; }, "1 when the player's area is loaded");
    watch("ar_start_loaded", [] { return stream().loaded(stream().start) ? 1.0 : 0.0; }, "1 when the area of the level's start is loaded");
}

std::string areaStreamNote(const GameContext& ctx, int area) {
    const Stream& s = stream();
    if (s.slots.empty()) return {};
    if (area < 0) return s.streaming ? std::format("streaming within {} hops", s.hopLimit()) : "all loaded";
    if (area >= static_cast<int>(s.slots.size())) return {};
    const int h = areaHops(ctx.scene.world.areas, s.area)[static_cast<std::size_t>(area)];
    const char* state[] = {"unloaded", "loading", "loaded"};
    return std::format("{}, {}", h < 0 ? std::string("no path") : std::format("{} hops", h), state[static_cast<int>(s.slots[static_cast<std::size_t>(area)].state)]);
}

bool areaStreamLoaded(int area) { return stream().loaded(area); }

void setAreaHooks(AreaHook loaded, AreaHook unloaded) {
    Stream& s = stream();
    s.onLoaded = std::move(loaded);
    s.onUnloaded = std::move(unloaded);
}

void beginAreaStream(GameContext& ctx) {
    endAreaStream(ctx);
    Stream& s = stream();
    ctx.scene.world.areas = buildAreas(ctx.scene.world.map);
    const int total = static_cast<int>(ctx.scene.world.areas.areas.size());
    s.slots.assign(static_cast<std::size_t>(total), {});
    const auto start = ctx.scene.world.spawns.find("start");
    s.start = s.area = areaAt(ctx.scene.world.areas, start != ctx.scene.world.spawns.end() ? start->second.position : ctx.scene.world.map.spawn);
    s.streaming = s.enabled && s.enabled->asBool() && !(s.instant && s.instant());
    dangine::LoadStats* stats = &ctx.scene.loadStats;

    const std::vector<AreaPart> strays = buildAreaParts(ctx.scene.world.map, ctx.scene.world.lighting, ctx.scene.world.areas, ctx.scene.world.surfaces, -1);
    stats->mark("meshes");
    if (!s.streaming) { // every area, with one edges mesh over the whole level
        const std::size_t first = ctx.scene.world.view.statics.size();
        MeshData shape;
        for (int a = -1; a < total; ++a) {
            const std::vector<AreaPart> parts = a < 0 ? strays : buildAreaParts(ctx.scene.world.map, ctx.scene.world.lighting, ctx.scene.world.areas, ctx.scene.world.surfaces, a);
            stats->mark("meshes");
            addStatics(ctx, a, parts, nullptr, stats);
            for (const AreaPart& p : parts) append(shape, p.mesh);
            if (a >= 0) s.slots[static_cast<std::size_t>(a)].state = Slot::State::Loaded;
        }
        if (ctx.scene.world.view.statics.size() > first) ctx.scene.world.view.statics[first].edges = ctx.scene.renderer->createMesh(featureEdges(shape));
        stats->mark("edges");
        for (int a = 0; a < total && s.onLoaded; ++a) s.onLoaded(ctx, a);
        return;
    }
    s.source = std::make_shared<const AreaSource>(AreaSource{ctx.scene.world.map, ctx.scene.world.lighting, ctx.scene.world.areas, ctx.scene.world.surfaces});
    const MeshData strayEdges = edgesOf(strays);
    stats->mark("edges");
    addStatics(ctx, -1, strays, &strayEdges, stats);
    // What stands around the start is there on the first frame; the rest streams in.
    const std::vector<int> hops = areaHops(ctx.scene.world.areas, s.start);
    for (int a = 0; a < total; ++a) {
        if (s.start < 0 || (hops[static_cast<std::size_t>(a)] >= 0 && hops[static_cast<std::size_t>(a)] <= s.hopLimit())) loadNow(ctx, a, stats);
    }
}

void endAreaStream(GameContext& ctx) {
    Stream& s = stream();
    for (Slot& slot : s.slots) {
        if (slot.job) slot.job.cancel();
    }
    s.slots.clear();
    s.source.reset();
    s.onLoaded = s.onUnloaded = nullptr;
    ++s.generation;
    s.streaming = false;
    s.area = s.start = -1;
    s.visible = 0;
    ctx.scene.world.areas = {};
}

void areaStreamUpdate(GameContext& ctx, const std::vector<int>& visible) {
    Stream& s = stream();
    const int total = static_cast<int>(s.slots.size());
    if (total == 0 || total != static_cast<int>(ctx.scene.world.areas.areas.size())) return; // outdoors, or no areas
    s.visible = visible.size();
    if (const int here = areaAt(ctx.scene.world.areas, ctx.player->body().position); here >= 0) s.area = here;
    if (!s.streaming) return;
    if (s.instant && s.instant()) { // the editor opened: everything, now
        s.streaming = false;
        for (int a = 0; a < total; ++a) {
            Slot& slot = s.slots[static_cast<std::size_t>(a)];
            if (slot.state == Slot::State::Loaded) continue;
            if (slot.job) slot.job.cancel(), slot.job = {};
            loadNow(ctx, a, nullptr);
        }
        return;
    }
    const int n = s.hopLimit();
    const std::vector<int> hops = areaHops(ctx.scene.world.areas, s.area);
    for (int a = 0; a < total; ++a) {
        const int h = hops[static_cast<std::size_t>(a)];
        const bool seen = std::find(visible.begin(), visible.end(), a) != visible.end();
        const bool want = s.area < 0 || seen || (h >= 0 && h <= n);     // nowhere known: everything
        const bool keep = s.area < 0 || seen || (h >= 0 && h <= n + 2); // hysteresis
        const float priority = seen || h < 0 ? 0.0f : static_cast<float>(h);
        Slot& slot = s.slots[static_cast<std::size_t>(a)];
        switch (slot.state) {
        case Slot::State::Unloaded:
            if (want) submit(ctx, a, priority);
            break;
        case Slot::State::Pending:
            if (!keep) slot.job.cancel(), slot.job = {}, slot.state = Slot::State::Unloaded;
            else jobs().setPriority(slot.job, priority);
            break;
        case Slot::State::Loaded:
            if (!keep) unload(ctx, a);
            break;
        }
    }
}

void areaStreamOverlay(const GameContext& ctx) {
    const Stream& s = stream();
    if (s.slots.empty() || !ImGui::CollapsingHeader("Areas", ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::Text("%zu areas: %d loaded  %d loading  %zu visible", s.slots.size(), s.count(Slot::State::Loaded),
                s.count(Slot::State::Pending), s.visible);
    ImGui::Text("%s (%d hops)  player in area %d  %zu portals", s.streaming ? "streaming" : "all loaded", s.hopLimit(), s.area,
                ctx.scene.world.areas.portals.size());
}

std::vector<int> areaHops(const AreaGraph& graph, int from) {
    std::vector<int> hops(graph.areas.size(), -1);
    if (from < 0 || from >= static_cast<int>(graph.areas.size())) return hops;
    std::deque<int> open{from};
    hops[static_cast<std::size_t>(from)] = 0;
    while (!open.empty()) {
        const int a = open.front();
        open.pop_front();
        for (const int p : graph.areas[static_cast<std::size_t>(a)].portals) {
            const AreaPortal& portal = graph.portals[static_cast<std::size_t>(p)];
            const int b = portal.areas[0] == a ? portal.areas[1] : portal.areas[0];
            if (b < 0 || hops[static_cast<std::size_t>(b)] >= 0) continue;
            hops[static_cast<std::size_t>(b)] = hops[static_cast<std::size_t>(a)] + 1;
            open.push_back(b);
        }
    }
    return hops;
}

std::vector<AreaPart> buildAreaParts(const GridMap& map, const GridLighting& lighting, const AreaGraph& graph,
                                     const dangine::SurfaceTextures& textures, int area) {
    // The tiles to cover: the area's bounds, or (-1) every storey's plan.
    glm::ivec2 lo, hi; // [lo, hi)
    GridTileRect region;
    if (area >= 0) {
        const Area& a = graph.areas[static_cast<std::size_t>(area)];
        if (a.tiles.empty()) return {};
        lo = hi = a.tiles.front();
        for (const glm::ivec2 t : a.tiles) lo = glm::min(lo, t), hi = glm::max(hi, t);
        hi += 1;
        region.keep = [&graph, area](glm::ivec2 tile, int storey) { return areaAtCell(graph, tile, storey) == area; };
    } else {
        map.tileBounds(lo, hi);
        bool any = false;
        for (int st = 0; st < map.storeyCount() && !any; ++st) {
            for (int r = lo.y; r < hi.y && !any; ++r) {
                for (int c = lo.x; c < hi.x && !any; ++c) any = map.isOpen(c, r, st) && areaAtCell(graph, {c, r}, st) < 0;
            }
        }
        if (!any) return {};
        region.keep = [&graph](glm::ivec2 tile, int storey) { return areaAtCell(graph, tile, storey) < 0; };
    }
    std::vector<AreaPart> parts;
    const glm::ivec2 q0 = textures.squareOf(lo), q1 = textures.squareOf(hi - 1);
    for (int qr = q0.y; qr <= q1.y; ++qr) {
        for (int qc = q0.x; qc <= q1.x; ++qc) {
            const glm::ivec2 corner(qc * textures.size, qr * textures.size);
            region.c0 = std::max(lo.x, corner.x);
            region.r0 = std::max(lo.y, corner.y);
            region.c1 = std::min(hi.x, corner.x + textures.size);
            region.r1 = std::min(hi.y, corner.y + textures.size);
            GridMapMeshes meshes = buildGridMapMeshes(map, lighting, region);
            const std::pair<MeshData*, AreaPart::Surface> surfaces[] = {
                {&meshes.floor, AreaPart::Surface::Floor}, {&meshes.ceiling, AreaPart::Surface::Ceiling}, {&meshes.walls, AreaPart::Surface::Walls}};
            for (const auto& [mesh, surface] : surfaces) {
                if (mesh->indices.empty()) continue;
                const std::string& texture = surface == AreaPart::Surface::Floor     ? textures.floor(corner)
                                             : surface == AreaPart::Surface::Ceiling ? textures.ceiling(corner)
                                                                                     : textures.wall(corner);
                parts.push_back({surface, texture, std::move(*mesh)});
            }
        }
    }
    return parts;
}
