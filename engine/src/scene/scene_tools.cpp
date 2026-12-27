// MCP tools for driving a scene: query the player, walk somewhere, look, jump, probe, and an ASCII
// top-down map that is far cheaper to read than a screenshot.
#include <dangine/scene_tools.h>
#include <dangine/math.h>

#include <dangine/camera/active_camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/scene_node.h>
#include <dangine/camera/iso_camera.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/probe.h>

#include <glm/gtc/constants.hpp>
#include <nlohmann/json.hpp>
#include <cmath>
#include <format>
#include <map>
#include <set>

using nlohmann::json;

namespace {

json parseArgs(std::string_view text) {
    json j = json::parse(text, nullptr, false);
    return j.is_object() ? j : json::object();
}

dangine::ToolReply ok(const json& j) { return {j.dump(2), false}; }
dangine::ToolReply noScene() { return {"no scene is running", true}; }
dangine::ToolReply err(std::string message) { return {std::move(message), true}; }

json vec(const glm::vec3& v) {
    auto r = [](float x) { return std::round(x * 1000.0f) / 1000.0f; };
    return json::array({r(v.x), r(v.y), r(v.z)});
}

// Resolves {"x":..,"z":..} or {"tile":[c,r]} to a floor position.
bool targetFromArgs(const json& a, const dangine::GridMap& map, glm::vec3& out, std::string& error) {
    if (a.contains("tile") && a["tile"].is_array() && a["tile"].size() == 2) {
        out = dangine::gridTileCenter(map, {a["tile"][0].get<int>(), a["tile"][1].get<int>()});
        return true;
    }
    if (a.contains("x") && a.contains("z")) {
        out = {a["x"].get<float>(), 0.0f, a["z"].get<float>()};
        // Without y: on the grid floor there (not at 0, which can be inside a lowered ceiling).
        out.y = a.contains("y") ? a["y"].get<float>() : dangine::gridFloorHeight(map, out);
        return true;
    }
    error = "give either \"x\" and \"z\" (world units) or \"tile\": [column, row]";
    return false;
}

char headingGlyph(float yaw) {
    // yaw 0 faces -Z (up on the map), 90 deg faces -X (left).
    const int octant = static_cast<int>(std::lround(yaw / glm::half_pi<float>())) & 3;
    static constexpr char kGlyphs[4] = {'^', '<', 'v', '>'};
    return kGlyphs[octant];
}

// The view the player is seen through: the game's camera rig, or the first-person camera.
json viewJson(const dangine::Scene& scene) {
    const dangine::Camera cam = dangine::activeCamera(scene);
    json v = {{"kind", dangine::activeCameraKind(scene)},
              {"position", vec(cam.position)},
              {"yaw_deg", std::round(glm::degrees(cam.yaw) * 10.0f) / 10.0f},
              {"pitch_deg", std::round(glm::degrees(cam.pitch) * 10.0f) / 10.0f},
              {"ortho", cam.ortho}};
    if (const auto* iso = dynamic_cast<const dangine::IsoCamera*>(dangine::cameraAt(scene, scene.activeCamera)))
        v["target"] = vec(iso->worldFocus());
    return v;
}

json stateJson(const dangine::Player& p, const dangine::GridMap& map, const dangine::Scene& scene) {
    const auto& b = p.body();
    const glm::ivec2 tile = dangine::gridTileAt(map, b.position);
    json goal = {{"status", dangine::Player::statusName(p.goalStatus())}};
    if (p.goalStatus() != dangine::Player::GoalStatus::Idle) {
        goal["target"] = vec(p.goalTarget());
        goal["distance"] = std::round(p.goalDistance() * 1000.0f) / 1000.0f;
        goal["waypoint"] = std::format("{}/{}", p.waypointIndex() + 1, p.waypoints().size());
    }
    return {
        {"feet", vec(b.position)},
        {"eye", vec(p.camera().position)},
        {"velocity", vec(b.velocity)},
        {"speed", std::round(std::hypot(b.velocity.x, b.velocity.z) * 1000.0f) / 1000.0f},
        {"yaw_deg", std::round(glm::degrees(p.camera().yaw) * 10.0f) / 10.0f},
        {"pitch_deg", std::round(glm::degrees(p.camera().pitch) * 10.0f) / 10.0f},
        {"on_ground", b.onGround},
        {"noclip", p.noclip()},
        {"tile", {tile.x, tile.y}},
        {"goal", goal},
        {"facing_deg", std::round(glm::degrees(p.playerBody().facing()) * 10.0f) / 10.0f},
        {"view", viewJson(scene)},
    };
}

} // namespace

void dangine::registerSceneTools(Player& player, Scene& scene, SceneToolHooks hooks) {
    registerSceneTools(player, [c = &scene] { return c; }, std::move(hooks));
}

void dangine::registerSceneTools(Player& player, SceneSource src, SceneToolHooks hooks) {
    using dangine::ToolSpec;
    dangine::Player* p = &player;

    dangine::addTool(ToolSpec{
        "entity_list",
        "Entities in the level with their components: kind, position, tile, distance from the player, "
        "and when present hp, AI state, pickup item, solid, light. Optional \"kind\" filter. Sorted by distance. \"pos\" is in the world; a parented entity also has \"parent\" and \"local\" (its position relative to the parent).",
        R"json({"type":"object","properties":{"kind":{"type":"string"}}})json", false,
        [p, hooks, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const std::string kind = parseArgs(text).value("kind", "");
            const glm::vec3 feet = p->body().position;
            json list = json::array();
            c->registry.each<dangine::Name, dangine::Transform>([&](dangine::EntityId e, dangine::Name& n, dangine::Transform& local) {
                if (e == c->playerEntity || c->registry.has<dangine::ToolOnly>(e) || (!kind.empty() && n.kind != kind)) return;
                const glm::vec3 at = dangine::worldPosition(*c, e); // a child's Transform is local (scene_node.h)
                const glm::ivec2 tile = dangine::gridTileAt(*m, at);
                const float d = std::hypot(at.x - feet.x, at.z - feet.z);
                json j = {{"id", e}, {"kind", n.kind}, {"pos", vec(at)}, {"tile", {tile.x, tile.y}},
                          {"distance", std::round(d * 100.0f) / 100.0f}};
                if (const dangine::EntityId parent = dangine::parentOf(*c, e); parent != dangine::kNoEntity) {
                    j["parent"] = parent;
                    j["local"] = vec(local.position);
                }
                if (hooks.describe) hooks.describe(*c, e, j);
                if (c->registry.has<dangine::Solid>(e)) j["solid"] = true;
                if (c->registry.has<dangine::LightSource>(e)) j["light"] = true;
                if (const dangine::Animator* an = c->registry.get<dangine::Animator>(e); an && an->player.clip()) {
                    j["clip"] = an->clip;
                    j["clip_time"] = std::round(an->player.time() * 1000.0f) / 1000.0f;
                }
                list.push_back(j);
            });
            std::sort(list.begin(), list.end(),
                      [](const json& a, const json& b) { return a["distance"].get<float>() < b["distance"].get<float>(); });
            json player = json::object();
            if (hooks.player) hooks.player(*c, player);
            return ok({{"player", player}, {"entities", list}});
        }});

    dangine::addTool(ToolSpec{
        "player_state",
        "Player position (feet/eye), velocity, speed, view angles, ground contact, map tile, the "
        "autopilot goal status, where the body faces and the view it is seen through (\"view\": the game's "
        "camera rig with its direction 0-7, 0 north and clockwise, or the first-person camera). World: +X east, "
        "+Z south, yaw 0 faces north (-Z), 90 faces west.",
        R"json({"type":"object","properties":{}})json", false,
        [p, src](std::string_view) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m; return ok(stateJson(*p, *m, *c)); }});

    dangine::addTool(ToolSpec{
        "player_goto",
        "Walk the player to a position using real movement physics (grid path-finding + steering). "
        "Returns immediately; the walk happens over the following game updates. Poll player_state, "
        "or in run_script use {\"until\":{\"watch\":\"pl_goal_active\",\"eq\":0}}. Moving keys cancel it.",
        R"json({"type":"object","properties":{
            "x":{"type":"number"},"z":{"type":"number"},
            "tile":{"type":"array","items":{"type":"integer"},"description":"[column, row] from map_view"},
            "run":{"type":"boolean","description":"run instead of walk (default false)"}}})json",
        true,
        [p, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const json a = parseArgs(text);
            glm::vec3 target;
            std::string error;
            if (!targetFromArgs(a, *m, target, error)) return err(error);
            if (!p->goTo(target, a.value("run", false), error)) return err(error);
            return ok({{"status", "moving"},
                       {"target", vec(target)},
                       {"waypoints", p->waypoints().size()},
                       {"distance", std::round(p->goalDistance() * 1000.0f) / 1000.0f}});
        }});

    dangine::addTool(ToolSpec{
        "player_look",
        "Set the view: {\"yaw\": deg, \"pitch\": deg} or {\"at\": [x, y, z]}, optionally eased over "
        "\"duration\" seconds (animated in-game, smooth). {\"track\": [x, y, z]} keeps looking at a point every "
        "frame (also while moving/gliding) until {\"track\": false} or another look. Under a game's camera rig "
        "the rig turns to the nearest of its 8 directions (eased when duration > 0) and pitches, and the body "
        "faces the yaw.",
        R"json({"type":"object","properties":{"yaw":{"type":"number"},"pitch":{"type":"number"},
            "at":{"type":"array","items":{"type":"number"}},
            "duration":{"type":"number","description":"seconds to ease the turn (default 0 = instant)"},
            "track":{"description":"[x, y, z] to follow, or false to stop"}}})json",
        true,
        [p, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const json a = parseArgs(text);
            const float duration = a.value("duration", 0.0f);
            const auto point = [](const json& v) {
                return glm::vec3(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
            };
            if (a.contains("track")) {
                if (a["track"].is_array() && a["track"].size() == 3) {
                    p->track(point(a["track"]));
                } else {
                    p->stopTracking();
                }
            } else if (a.contains("at") && a["at"].size() == 3) {
                p->stopTracking();
                p->lookAt(point(a["at"]), duration);
            } else if (c->activeCamera != dangine::kNoEntity) { // the game's view (its own rule may snap it)
                p->stopTracking();
                const dangine::Camera cam = dangine::activeCamera(*c);
                const float yaw = a.value("yaw", glm::degrees(cam.yaw)), pitch = a.value("pitch", glm::degrees(cam.pitch));
                if (a.contains("yaw")) p->lookAngles(yaw, 0.0f);
                dangine::aimActiveCamera(*c, yaw, pitch, duration);
            } else {
                p->stopTracking();
                p->lookAngles(a.value("yaw", glm::degrees(p->camera().yaw)),
                              a.value("pitch", glm::degrees(p->camera().pitch)), duration);
            }
            json reply = {{"yaw_deg", glm::degrees(p->camera().yaw)},
                          {"pitch_deg", glm::degrees(p->camera().pitch)},
                          {"tracking", p->tracking()}};
            if (c->activeCamera != dangine::kNoEntity) reply["view"] = viewJson(*c);
            return ok(reply);
        }});

    dangine::addTool(ToolSpec{"player_jump", "Jump on the next game update (only works when on the ground).",
                              R"json({"type":"object","properties":{}})json", true, [p](std::string_view) {
                                  p->requestJump();
                                  return ok({{"jump", "requested"}, {"on_ground", p->body().onGround}});
                              }});

    dangine::addTool(ToolSpec{"player_stop", "Cancel the current player_goto.", R"json({"type":"object","properties":{}})json",
                              true, [p](std::string_view) {
                                  p->stop();
                                  return ok({{"goal", dangine::Player::statusName(p->goalStatus())}});
                              }});

    dangine::addTool(ToolSpec{
        "player_teleport",
        "Place the player's feet at {\"x\",\"z\"[,\"y\"]} (no y: on the floor there) or {\"tile\": [c, r]}, velocity zeroed. With "
        "\"duration\" it glides there smoothly in-game (camera moves; physics paused during the glide). "
        "\"ease\": false gives constant speed, for chaining segments.",
        R"json({"type":"object","properties":{"x":{"type":"number"},"y":{"type":"number"},"z":{"type":"number"},
            "tile":{"type":"array","items":{"type":"integer"}},
            "duration":{"type":"number"},"ease":{"type":"boolean"}}})json",
        true, [p, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const json a = parseArgs(text);
            glm::vec3 target;
            std::string error;
            if (!targetFromArgs(a, *m, target, error)) return err(error);
            if (const float duration = a.value("duration", 0.0f); duration > 0.0f) {
                p->glideTo(target, duration, a.value("ease", true));
                return ok({{"status", "gliding"}, {"target", vec(target)}, {"duration", duration}});
            }
            p->teleport(target);
            return ok(stateJson(*p, *m, *c));
        }});

    dangine::addTool(ToolSpec{
        "player_orbit",
        "Fly the camera around a point, looking at it (computed every frame in-game, perfectly smooth). "
        "Starts at angle 0 (+Z side of the centre), so glide to {x: cx, y: height - eye, z: cz + rz} first "
        "for a seamless start. Ends where it finishes; poll player_state or wait lap_seconds * laps.",
        R"json({"type":"object","properties":{"centre":{"type":"array","items":{"type":"number"}},
            "radius":{"type":"array","items":{"type":"number"},"description":"[rx, rz]"},
            "height":{"type":"number","description":"eye height"},"lap_seconds":{"type":"number"},
            "laps":{"type":"number"}},"required":["centre","radius","height"]})json",
        true, [p](std::string_view text) {
            const json a = parseArgs(text);
            if (!a["centre"].is_array() || a["centre"].size() != 3 || !a["radius"].is_array() || a["radius"].size() != 2) {
                return err("centre is [x, y, z], radius is [rx, rz]");
            }
            const glm::vec3 c(a["centre"][0].get<float>(), a["centre"][1].get<float>(), a["centre"][2].get<float>());
            const float lap = a.value("lap_seconds", 12.0f), laps = a.value("laps", 1.0f);
            p->orbit(c, {a["radius"][0].get<float>(), a["radius"][1].get<float>()}, a["height"].get<float>(), lap, laps);
            return ok({{"status", "orbiting"}, {"seconds", lap * laps}});
        }});

    dangine::addTool(ToolSpec{
        "player_flythrough",
        "Fly the camera through the level along a smooth curve at constant speed, looking ahead (in-game, "
        "per frame). Give \"tiles\": [[c, r], ...] (flown at \"eye\" height, default 1.6) or \"points\": "
        "[[x, y, z], ...] camera positions. Mouse look cancels it.",
        R"json({"type":"object","properties":{
            "tiles":{"type":"array","items":{"type":"array","items":{"type":"integer"}}},
            "points":{"type":"array","items":{"type":"array","items":{"type":"number"}}},
            "eye":{"type":"number"},"speed":{"type":"number","description":"m/s, default 4"}}})json",
        true, [p, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const json a = parseArgs(text);
            std::vector<glm::vec3> pts;
            const float eye = a.value("eye", 1.6f);
            for (const auto& t : a.value("tiles", json::array())) {
                pts.push_back(dangine::gridTileCenter(*m, {t[0].get<int>(), t[1].get<int>()}) + glm::vec3(0, eye, 0));
            }
            for (const auto& q : a.value("points", json::array())) {
                pts.emplace_back(q[0].get<float>(), q[1].get<float>(), q[2].get<float>());
            }
            if (pts.size() < 2) return err("need at least 2 tiles or points");
            p->flyThrough(pts, a.value("speed", 4.0f));
            return ok({{"status", "flying"}, {"points", pts.size()}});
        }});

    dangine::addTool(ToolSpec{"player_noclip", "Fly through walls on/off: {\"on\": true|false}.",
                              R"json({"type":"object","properties":{"on":{"type":"boolean"}},"required":["on"]})json", true,
                              [p](std::string_view text) {
                                  p->setNoclip(parseArgs(text).value("on", false));
                                  return ok({{"noclip", p->noclip()}});
                              }});

    dangine::addTool(ToolSpec{
        "probe",
        "Cast a ray and say what it hits: an entity (kind, id, bounds), a wall (tile, side, texture), "
        "floor/ceiling (tile, texture) or terrain (biome), with distance and point. Default: from the "
        "player's eye along the view. Options: \"from\" [x,y,z]; \"yaw\"/\"pitch\" in degrees (as "
        "player_look); \"at\" [x,y,z] to aim at a point; \"fan\": {\"count\", \"spread\"} for a horizontal "
        "sweep (spread in degrees, centred on the aim); \"max\" distance (60). {\"cursor\": true}: along the ray "
        "under the free cursor through the active view (the camera rig's in a game aimed with the mouse); \"ground\" "
        "is where it meets the floor the player stands on.",
        R"json({"type":"object","properties":{"from":{"type":"array","items":{"type":"number"}},
            "yaw":{"type":"number"},"pitch":{"type":"number"},"at":{"type":"array","items":{"type":"number"}},
            "fan":{"type":"object","properties":{"count":{"type":"integer"},"spread":{"type":"number"}}},
            "max":{"type":"number"},"cursor":{"type":"boolean"}}})json",
        false, [p, hooks, src](std::string_view text) { Scene* c = src(); if (!c) return noScene(); const dangine::GridMap* m = &c->world.map; (void)m;
            const json a = parseArgs(text);
            if (a.value("cursor", false)) {
                const auto ray = c->renderer ? dangine::cursorRay(dangine::activeCamera(*c), *c->renderer) : std::nullopt;
                if (!ray) return err("no free cursor over the picture (captured, or off the picture)");
                json hit = dangine::probeRay(*c, ray->origin, ray->dir, a.value("max", 500.0f));
                if (hit.contains("id") && hooks.probed) hooks.probed(*c, hit["id"].get<dangine::EntityId>(), hit);
                hit["from"] = vec(ray->origin);
                hit["dir"] = vec(ray->dir);
                // Where it meets the floor the player stands on (a view from outside the level may hit its shell first).
                if (const auto g = dangine::groundPoint(*ray, p->body().position.y)) hit["ground"] = vec(*g);
                return ok(hit);
            }
            const auto v3 = [](const json& j) { return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()); };
            const glm::vec3 from = a.contains("from") ? v3(a["from"]) : p->camera().position;
            float yaw = p->camera().yaw, pitch = p->camera().pitch;
            if (a.contains("yaw")) yaw = glm::radians(a["yaw"].get<float>());
            if (a.contains("pitch")) pitch = glm::radians(a["pitch"].get<float>());
            if (a.contains("at")) {
                const glm::vec3 d = v3(a["at"]) - from;
                yaw = math::viewYaw(d);
                pitch = math::viewPitch(d);
            }
            const float maxDistance = a.value("max", 60.0f);
            const auto cast = [&](float y) {
                const glm::vec3 dir(-std::sin(y) * std::cos(pitch), std::sin(pitch), -std::cos(y) * std::cos(pitch));
                json hit = dangine::probeRay(*c, from, dir, maxDistance);
                if (hit.contains("id") && hooks.probed) hooks.probed(*c, hit["id"].get<dangine::EntityId>(), hit);
                hit["yaw"] = std::round(glm::degrees(y) * 10.0f) / 10.0f;
                return hit;
            };
            if (!a.contains("fan")) return ok(cast(yaw));
            const int count = std::clamp(a["fan"].value("count", 9), 1, 181);
            const float spread = glm::radians(a["fan"].value("spread", 60.0f));
            json hits = json::array();
            for (int i = 0; i < count; ++i) {
                const float k = count == 1 ? 0.0f : static_cast<float>(i) / static_cast<float>(count - 1) - 0.5f;
                hits.push_back(cast(yaw - k * spread)); // left to right
            }
            return ok({{"from", vec(from)}, {"pitch", std::round(glm::degrees(pitch) * 10.0f) / 10.0f}, {"hits", hits}});
        }});

    dangine::addTool(ToolSpec{
        "map_view",
        "ASCII top-down map: # wall, . floor, player as ^ < v > (facing), X goto target, * path. "
        "Rows count from north (-Z), labelled with world rows; tile [c, r] spans x [c+1) and z [r, r+1) times tileSize. Entities are "
        "letters, one per kind (legend under the map); {\"entities\": false} hides them.", R"json({"type":"object", "properties":{"entities":{"type":"boolean"}}})json", false, [p, src](std::string_view text) { Scene* ctx = src(); if (!ctx) return noScene(); const dangine::GridMap* m = &ctx->world.map;
            std::vector<std::string> rows = m->rows;
            for (auto& row : rows) {
                row.resize(static_cast<std::size_t>(m->width()), ' ');
                for (char& c : row) {
                    if (c == 'S') c = '.';
                }
            }
            const glm::ivec2 o = m->origin; // rows[0][0] is world tile o (a grown grid)
            auto plot = [&](glm::ivec2 t, char c) {
                t -= o;
                if (t.y >= 0 && t.y < m->height() && t.x >= 0 && t.x < m->width()) {
                    rows[static_cast<std::size_t>(t.y)][static_cast<std::size_t>(t.x)] = c;
                }
            };
            // Entities as letters, one per kind (a-z, then A-Z without X: that is the goto target).
            std::map<std::string, char> letters;
            if (parseArgs(text).value("entities", true)) {
                static constexpr std::string_view kGlyphs = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWYZ";
                std::set<std::string> kinds;
                ctx->registry.each<dangine::Name, dangine::Transform>([&](dangine::EntityId e, dangine::Name& n, dangine::Transform&) {
                    if (e != ctx->playerEntity) kinds.insert(n.kind);
                });
                for (const std::string& k : kinds) letters[k] = letters.size() < kGlyphs.size() ? kGlyphs[letters.size()] : '?';
                ctx->registry.each<dangine::Name, dangine::Transform>([&](dangine::EntityId e, dangine::Name& n, dangine::Transform& t) {
                    if (e != ctx->playerEntity) plot(dangine::gridTileAt(*m, t.position), letters[n.kind]);
                });
            }
            if (p->goalActive()) {
                for (std::size_t i = p->waypointIndex(); i < p->waypoints().size(); ++i) {
                    plot(dangine::gridTileAt(*m, p->waypoints()[i]), '*');
                }
                plot(dangine::gridTileAt(*m, p->goalTarget()), 'X');
            }
            plot(dangine::gridTileAt(*m, p->body().position), headingGlyph(p->camera().yaw));

            std::string header = "    ";
            for (int c = o.x; c < o.x + m->width(); ++c) header += static_cast<char>('0' + ((c % 10) + 10) % 10);
            std::string out = std::format("{} (tileSize {}", m->name, m->tileSize);
            if (o != glm::ivec2(0)) out += std::format(", gridOrigin [{}, {}]: columns from {}", o.x, o.y, o.x);
            out += std::format(")\n{}\n", header);
            for (int r = 0; r < m->height(); ++r) {
                out += std::format("{:3} {}\n", r + o.y, rows[static_cast<std::size_t>(r)]);
            }
            if (!letters.empty()) {
                out += "legend:";
                for (const auto& [kind, ch] : letters) out += std::format(" {}={}", ch, kind);
                out += "\n";
            }
            return dangine::ToolReply{out, false};
        }});
}
