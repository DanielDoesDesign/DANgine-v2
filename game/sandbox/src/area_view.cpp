#include "area_view.h"
#include <dangine/area_stream.h>

#include "game_context.h"
#include <dangine/player.h>

#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/renderer.h>

#include <algorithm>
#include <chrono>
#include <format>
#include <string>

namespace {

constexpr glm::ivec2 kEdgeStep[4] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}}; // the tile across edge N, E, S, W
constexpr glm::vec2 kCorner[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};       // NW, NE, SE, SW (local)

// The graph built here while the level load does not fill ctx.scene.world.areas, and the load it is for.
struct BuiltAreas {
    std::chrono::steady_clock::time_point load{};
    bool valid = false;
    dangine::AreaGraph graph;
};
BuiltAreas& built() {
    static BuiltAreas b;
    return b;
}

// The line meshes drawn for a graph (one per palette colour in use, then the portals), and what they
// were made from.
struct AreaMeshes {
    const dangine::AreaGraph* graph = nullptr;
    std::chrono::steady_clock::time_point load{};
    dangine::Renderer* renderer = nullptr;
    std::vector<std::pair<int, dangine::MeshHandle>> meshes; // colour (-1: portals), mesh
};
AreaMeshes& meshes() {
    static AreaMeshes m;
    return m;
}

bool cvarOn(const char* name) {
    const dangine::CVar* v = dangine::cvars().find(name);
    return v && v->asBool();
}

glm::vec3 playerFeet(GameContext& ctx) { return ctx.scene.player->body().position + glm::vec3(0.0f, 0.1f, 0.0f); }

} // namespace

const std::vector<glm::vec4>& areaPalette() {
    static const std::vector<glm::vec4> palette = {
        {1.00f, 0.35f, 0.30f, 1.0f}, {0.30f, 0.85f, 0.35f, 1.0f}, {0.35f, 0.55f, 1.00f, 1.0f}, {1.00f, 0.80f, 0.20f, 1.0f},
        {0.85f, 0.35f, 1.00f, 1.0f}, {0.20f, 0.90f, 0.90f, 1.0f}, {1.00f, 0.55f, 0.10f, 1.0f}, {0.65f, 1.00f, 0.25f, 1.0f},
    };
    return palette;
}

std::vector<int> areaColours(const dangine::AreaGraph& graph) {
    const int n = static_cast<int>(areaPalette().size());
    std::vector<int> colour(graph.areas.size(), -1);
    for (const dangine::Area& a : graph.areas) {
        std::vector<bool> taken(static_cast<std::size_t>(n), false);
        for (int p : a.portals) {
            for (int other : graph.portals[static_cast<std::size_t>(p)].areas) {
                if (other >= 0 && other != a.id && colour[static_cast<std::size_t>(other)] >= 0) taken[static_cast<std::size_t>(colour[static_cast<std::size_t>(other)])] = true;
            }
        }
        const auto free = std::find(taken.begin(), taken.end(), false);
        colour[static_cast<std::size_t>(a.id)] = free != taken.end() ? static_cast<int>(free - taken.begin()) : a.id % n;
    }
    return colour;
}

std::vector<AreaLine> areaLines(const dangine::AreaGraph& graph, const dangine::GridMap& map, float lift) {
    std::vector<AreaLine> lines;
    const std::vector<int> colour = areaColours(graph);
    const float ts = graph.tileSize;
    for (const dangine::Area& a : graph.areas) {
        for (const glm::ivec2 t : a.tiles) {
            const dangine::GridTile shape = map.tile(t.x, t.y);
            const auto corner = [&](int i) {
                return glm::vec3((static_cast<float>(t.x) + kCorner[i].x) * ts, shape.floor[static_cast<std::size_t>(i)] + lift,
                                 (static_cast<float>(t.y) + kCorner[i].y) * ts);
            };
            for (int e = 0; e < 4; ++e) {
                if (dangine::areaAtTile(graph, t + kEdgeStep[e]) == a.id) continue; // inside the area
                lines.push_back({corner(e), corner((e + 1) % 4), colour[static_cast<std::size_t>(a.id)]});
            }
        }
    }
    for (const dangine::AreaPortal& p : graph.portals) {
        for (std::size_t i = 0; i < p.polygon.size(); ++i) lines.push_back({p.polygon[i], p.polygon[(i + 1) % p.polygon.size()], -1});
    }
    return lines;
}

std::string areasText(const dangine::AreaGraph& graph, int id, const std::function<std::string(int)>& note) {
    const auto noted = [&](int area) {
        const std::string n = note ? note(area) : std::string();
        return n.empty() ? n : ", " + n;
    };
    const auto box = [](const dangine::AreaBounds& b) {
        return std::format("x {:.1f}..{:.1f}, y {:.1f}..{:.1f}, z {:.1f}..{:.1f}", b.min.x, b.max.x, b.min.y, b.max.y, b.min.z, b.max.z);
    };
    if (id < 0) {
        std::string out = std::format("areas: {}, portals: {}\n", graph.areas.size(), graph.portals.size());
        for (const dangine::Area& a : graph.areas)
            out += std::format("  {}: {} tiles, {}, {} portals{}\n", a.id, a.tiles.size(), box(a.bounds), a.portals.size(), noted(a.id));
        return out;
    }
    if (id >= static_cast<int>(graph.areas.size())) return std::format("areas: no area {} ({} areas)\n", id, graph.areas.size());
    const dangine::Area& a = graph.areas[static_cast<std::size_t>(id)];
    glm::ivec2 lo(1 << 30), hi(-(1 << 30));
    for (const glm::ivec2 t : a.tiles) lo = glm::min(lo, t), hi = glm::max(hi, t);
    std::string out = std::format("area {}: {} tiles (cols {}..{}, rows {}..{}), {}, {} portals{}\n", a.id, a.tiles.size(), lo.x, hi.x,
                                  lo.y, hi.y, box(a.bounds), a.portals.size(), noted(a.id));
    for (int p : a.portals) {
        const dangine::AreaPortal& portal = graph.portals[static_cast<std::size_t>(p)];
        glm::vec3 mid(0.0f), low(1e30f);
        for (const glm::vec3& v : portal.polygon) mid += v, low = glm::min(low, v);
        if (!portal.polygon.empty()) mid /= static_cast<float>(portal.polygon.size());
        out += std::format("  portal {} -> area {} at {:.1f}, {:.1f}, {:.1f}\n", p, portal.areas[0] == a.id ? portal.areas[1] : portal.areas[0],
                           mid.x, low.y, mid.z);
    }
    return out;
}

const dangine::AreaGraph& levelAreas(GameContext& ctx) {
    static const dangine::AreaGraph none;
    if (ctx.scene.world.terrain || ctx.scene.world.map.rows.empty()) return none;
    if (!ctx.scene.world.areas.areas.empty()) return ctx.scene.world.areas;
    BuiltAreas& b = built();
    if (!b.valid || b.load != ctx.scene.loadStats.start) {
        b.graph = dangine::buildAreas(ctx.scene.world.map);
        b.load = ctx.scene.loadStats.start;
        b.valid = true;
    }
    return b.graph;
}

int levelAreaAt(GameContext& ctx, const glm::vec3& point) { return dangine::areaAt(levelAreas(ctx), point); }

bool areasShown(bool editing) { return cvarOn(editing ? "ed_areas" : "r_show_areas"); }

void drawAreaView(GameContext& ctx, dangine::Renderer& r, bool editing) {
    if (!areasShown(editing)) return;
    const dangine::AreaGraph& graph = levelAreas(ctx);
    AreaMeshes& m = meshes();
    if (m.graph != &graph || m.load != ctx.scene.loadStats.start || m.renderer != &r) { // a new level (or rebuilt): new lines
        if (m.renderer == &r) {
            for (const auto& [colour, mesh] : m.meshes) r.destroyMesh(mesh);
        }
        m = {&graph, ctx.scene.loadStats.start, &r, {}};
        std::vector<dangine::MeshData> data(areaPalette().size() + 1); // per colour, then the portals
        for (const AreaLine& line : areaLines(graph, ctx.scene.world.map)) {
            dangine::MeshData& d = data[line.colour < 0 ? areaPalette().size() : static_cast<std::size_t>(line.colour)];
            for (const glm::vec3& p : {line.a, line.b}) {
                d.indices.push_back(static_cast<std::uint32_t>(d.vertices.size()));
                d.vertices.push_back({p, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec2(0.0f)});
            }
        }
        for (std::size_t i = 0; i < data.size(); ++i) {
            if (data[i].vertices.empty()) continue;
            data[i].lines = true;
            m.meshes.emplace_back(i < areaPalette().size() ? static_cast<int>(i) : -1, r.createMesh(data[i]));
        }
    }
    for (const auto& [colour, mesh] : m.meshes) {
        const glm::vec4 c = colour < 0 ? glm::vec4(1.0f) : areaPalette()[static_cast<std::size_t>(colour)];
        r.drawOverlayWire(mesh, glm::mat4(1.0f), glm::vec4(glm::vec3(c), 0.9f), mesh);
    }
}

void registerAreaView(GameContext& ctx) {
    GameContext* g = &ctx;
    dangine::cvars().add("r_show_areas", "0", "debug: draw the dungeon's areas (floor outlines, one colour each) and portals (white) over the game");
    dangine::console().addCommand("areas", "areas [id]: the level's dungeon areas (tiles, bounds, portals each) and the player's, or one area's details",
                                  [g](const dangine::Console::Args& args, std::string& out) {
                                      const dangine::AreaGraph& graph = levelAreas(*g);
                                      if (graph.areas.empty()) {
                                          out += "areas: none (not a dungeon)\n";
                                          return;
                                      }
                                      int id = -1;
                                      if (args.size() > 1) { // args[0] is the command
                                          try {
                                              id = std::stoi(args[1]);
                                          } catch (...) {
                                              out += "areas: the id is a number\n";
                                              return;
                                          }
                                      }
                                      out += areasText(graph, id, [g](int a) { return dangine::areaStreamNote(g->scene, a); });
                                      if (id < 0) {
                                          const std::string stream = dangine::areaStreamNote(g->scene, -1);
                                          out += std::format("player in area {}{}\n", levelAreaAt(*g, playerFeet(*g)), stream.empty() ? "" : "; " + stream);
                                      }
                                  });
}
