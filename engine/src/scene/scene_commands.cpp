#include <dangine/scene_commands.h>

#include <dangine/ai/brain_trace.h>
#include <dangine/camera/active_camera.h>
#include <dangine/area_entities.h>
#include <dangine/command_doc.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/core_systems.h>
#include <dangine/cutscene.h>
#include <dangine/cvar.h>
#include <dangine/devtools.h>
#include <dangine/errands.h>
#include <dangine/grid_map.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include <dangine/quests.h>
#include <dangine/reflect.h>
#include <dangine/rigs.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>
#include <dangine/scene_tree.h>
#include <dangine/heightfield.h>

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <string>

namespace dangine {

namespace {

std::string joined(const Console::Args& a, std::size_t from) {
    std::string text;
    for (std::size_t i = from; i < a.size(); ++i) text += (i > from ? " " : "") + a[i];
    return text;
}

void takeControl(Scene& scene) {
    if (scene.takeControl) scene.takeControl(); // tests and MCP drive the game directly
}

// On the ground `distance` metres in front of the player.
glm::vec3 inFront(const Scene& scene, float distance) {
    const glm::vec3 f = scene.player->camera().forward();
    glm::vec3 at = scene.player->body().position + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * distance;
    if (scene.world.terrain) at.y = scene.world.terrain->heightAt(at.x, at.z);
    return at;
}

EntityId nearestRig(Scene& scene) {
    const glm::vec3 at = scene.player->body().position;
    EntityId best = kNoEntity;
    float bestD = 1e30f;
    scene.registry.each<RigVisual, Transform>([&](EntityId e, RigVisual&, Transform& t) {
        const float d = glm::length(t.position - at);
        if (d < bestD) bestD = d, best = e;
    });
    return best;
}

std::string clipList(const Scene& scene, EntityId e) {
    std::string out;
    for (const Clip& clip : scene.registry.get<RigVisual>(e)->rig->rig.clips.clips) out += " " + clip.name;
    return out;
}

void levelCommands(const SceneSource& src) {
    Console& c = console();
    c.addCommand("level", "level [name] [spawn]: show or change the level (overworld, test_room)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2) {
                         out += std::format("{} ({})\n", s->world.name, s->world.title);
                         return;
                     }
                     takeControl(*s);
                     out += enterLevel(*s, a[1], a.size() > 2 ? a[2] : "start") ? "ok\n" : "failed (see log)\n";
                 });
    c.addCommand("scene_graph", "scene_graph: the entities as a tree (children under their parent): id, kind, category, local position",
                 [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n"); out += printSceneGraph(*s); });
    c.addCommand("scene_tree", "scene_tree: the frame's layers (-name: hidden), then the entities by parent: id, kind, [level n] or [spawned], panel=, hidden, eye-off",
                 [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n"); out += printSceneTree(*s); });
    c.addCommand("scene_layer", "scene_layer <layer> 0|1: hide or show a stage of the frame (sky, world, sprites, pixel_2d, picture, smooth_sprites, hud, a game's own; debug = C, editor = D). A view setting, not saved",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 3) return void(out += "usage: scene_layer <layer> 0|1\n");
                     out += setSceneLayerShown(*s, a[1], a[2] != "0") ? "ok\n" : std::format("no layer {}\n", a[1]);
                 });
    c.addCommand("scene_hide", "scene_hide <entity> 0|1: the scene tree's eye: hide an entity (and its children) in the view, gameplay unchanged",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 3) return void(out += "usage: scene_hide <entity> 0|1\n");
                     const EntityId e = static_cast<EntityId>(std::stoul(a[1]));
                     if (!s->registry.alive(e)) return void(out += std::format("no entity {}\n", a[1]));
                     setViewHidden(*s, e, a[2] != "0");
                     out += "ok\n";
                 });
    c.addCommand("scene_entity", "scene_entity <entity> [Component]: one entity as the scene tree's inspector sees it: kind, parent, children, world position, "
                                 "components; or one reflected component's fields (reflect.h)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2) return void(out += "usage: scene_entity <entity>\n");
                     const EntityId e = static_cast<EntityId>(std::stoul(a[1]));
                     if (!s->registry.alive(e)) return void(out += std::format("no entity {}\n", a[1]));
                     const Name* n = s->registry.get<Name>(e);
                     const glm::vec3 p = worldPosition(*s, e);
                     out += std::format("{} {}  parent {}  children {}  at ({:.2f}, {:.2f}, {:.2f})\n", e, n ? n->kind : "-", parentOf(*s, e),
                                        childrenOf(*s, e).size(), p.x, p.y, p.z);
                     std::string comps;
                     for (const std::string& name : componentsOf(*s, e)) comps += (comps.empty() ? "" : ", ") + name;
                     out += "components: " + (comps.empty() ? std::string("none of the engine's") : comps) + "\n";
                     if (a.size() > 2) {
                         const TypeInfo* t = findType(a[2]);
                         if (!t || !t->component || !t->has(s->registry, e)) return void(out += std::format("no reflected {} on it\n", a[2]));
                         out += describe(*t, t->get(s->registry, e));
                     }
                 });
    // For an LLM over MCP (docs/DEVTOOLS.md): find entities, read one as JSON, change a field live.
    c.addCommand("ent_find", "ent_find [text] [max=40] [--json]: entities whose kind contains the text (all without one): id, kind, world position, parent",
                 [src](const Console::Args& in, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     bool asJson = false;
                     const Console::Args a = Console::withoutFlag(in, "--json", asJson);
                     nlohmann::json list = nlohmann::json::array();
                     const std::string text = a.size() > 1 ? a[1] : "";
                     const int max = a.size() > 2 ? std::max(1, std::atoi(a[2].c_str())) : 40;
                     int found = 0, shown = 0;
                     for (EntityId e : s->registry.entities()) {
                         const Name* n = s->registry.get<Name>(e);
                         const std::string kind = n ? n->kind : "-";
                         if (!text.empty() && kind.find(text) == std::string::npos) continue;
                         if (++found > max) continue;
                         ++shown;
                         const glm::vec3 p = worldPosition(*s, e);
                         const EntityId parent = parentOf(*s, e);
                         if (asJson) {
                             const auto r2 = [](float v) { return std::round(static_cast<double>(v) * 100.0) / 100.0; };
                             nlohmann::json item{{"id", e}, {"kind", kind}, {"position", {r2(p.x), r2(p.y), r2(p.z)}}};
                             if (parent) item["parent"] = parent;
                             list.push_back(std::move(item));
                         } else out += std::format("{} {} ({:.2f}, {:.2f}, {:.2f}){}\n", e, kind, p.x, p.y, p.z, parent ? std::format(" under {}", parent) : "");
                     }
                     if (asJson) return void(out += nlohmann::json{{"found", found}, {"entities", list}}.dump(1) + "\n");
                     out += std::format("{} found{}\n", found, found > shown ? std::format(", {} shown (max=)", shown) : "");
                 });
    c.addCommand("ent", "ent <entity> [Component]: the entity as JSON: kind, parent, children, world position, every reflected component's "
                        "fields (others by name); or one component",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2) return void(out += "usage: ent <entity> [Component]\n");
                     const EntityId e = static_cast<EntityId>(std::strtoul(a[1].c_str(), nullptr, 10));
                     if (!s->registry.alive(e)) return void(out += std::format("no entity {}\n", a[1]));
                     nlohmann::ordered_json j;
                     const Name* n = s->registry.get<Name>(e);
                     const glm::vec3 p = worldPosition(*s, e);
                     j["id"] = e;
                     j["kind"] = n ? n->kind : "";
                     j["parent"] = parentOf(*s, e);
                     j["children"] = childrenOf(*s, e);
                     const auto r3 = [](float v) { return std::round(static_cast<double>(v) * 1000.0) / 1000.0; };
                     j["position"] = {r3(p.x), r3(p.y), r3(p.z)};
                     // Every reflected component it has (the engine's, its modules', the game's), then the
                     // engine's others by name.
                     nlohmann::ordered_json comps = nlohmann::ordered_json::object();
                     std::vector<std::string> others;
                     for (const TypeInfo* t : reflectedComponents()) {
                         if ((a.size() > 2 && t->name != a[2]) || !t->has(s->registry, e)) continue;
                         void* obj = t->get(s->registry, e);
                         nlohmann::ordered_json fields = nlohmann::ordered_json::object();
                         for (const FieldInfo& f : t->fields) fields[f.name] = fieldToJson(f, obj);
                         comps[t->name] = std::move(fields);
                     }
                     for (const ComponentType& c : componentTypes(*s, e))
                         if (!reflectionOf(*s, e, c) && (a.size() < 3 || c.name == a[2])) others.push_back(c.name);
                     j["components"] = std::move(comps);
                     if (!others.empty()) j["unreflected"] = others;
                     out += j.dump(1) + "\n";
                 });
    c.addCommand("ent_set", "ent_set <entity> <Component.field> <value>: change a reflected field live (value as JSON: 2.5, true, [1,0.5,0], \"text\"); "
                            "not kept: a reload undoes it (use tweak to keep one)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 4) return void(out += "usage: ent_set <entity> <Component.field> <value>\n");
                     const EntityId e = static_cast<EntityId>(std::strtoul(a[1].c_str(), nullptr, 10));
                     const std::size_t dot = a[2].find('.');
                     if (!s->registry.alive(e) || dot == std::string::npos) return void(out += "no such entity, or not Component.field\n");
                     const TypeInfo* t = findType(a[2].substr(0, dot));
                     const FieldInfo* f = t ? t->field(a[2].substr(dot + 1)) : nullptr;
                     void* obj = f && t->component && t->has(s->registry, e) ? t->get(s->registry, e) : nullptr;
                     if (!obj) return void(out += std::format("no reflected {} on entity {} (see ent {})\n", a[2], e, e));
                     std::string text;
                     for (std::size_t i = 3; i < a.size(); ++i) text += (i > 3 ? " " : "") + a[i];
                     nlohmann::json value = nlohmann::json::parse(text, nullptr, false);
                     if (value.is_discarded()) value = text;
                     const nlohmann::json was = fieldToJson(*f, obj);
                     if (!fieldFromJson(*f, obj, value)) return void(out += std::format("{} does not fit {}\n", value.dump(), a[2]));
                     out += std::format("{} {}: {} -> {}\n", e, a[2], was.dump(), fieldToJson(*f, obj).dump());
                 });
    watch("scene_layers_hidden", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        double n = 0;
        for (const SceneTreeLayer& l : sceneLayers(*s)) n += !l.shown;
        return n;
    }, "layers of the frame hidden by the scene tree (scene_layer)");
    watch("scene_eye_off", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        double n = 0;
        s->registry.each<ViewHidden>([&](EntityId, ViewHidden&) { ++n; });
        return n;
    }, "entities hidden by the scene tree's eye (scene_hide)");
    watch("scene_panels", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        double n = 0;
        s->registry.each<UiPanel>([&](EntityId, UiPanel&) { ++n; });
        return n;
    }, "entities that own a game UI panel (UiPanel)");
    const auto firstChild = [src] {
        EntityId found = kNoEntity;
        Scene* s = src();
        if (!s) return found;
        s->registry.each<LevelRef>([&](EntityId e, LevelRef&) { found = found ? found : (parentOf(*s, e) != kNoEntity ? e : kNoEntity); });
        return found;
    };
    watch("lvl_parented", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        double n = 0;
        s->registry.each<LevelRef>([&](EntityId e, LevelRef&) { n += parentOf(*s, e) != kNoEntity; });
        return n;
    }, "placed entities hanging under another (a level file's \"parent\")");
    watch("lvl_child_x", [src, firstChild] { const EntityId e = firstChild(); Scene* s = src(); return e && s ? worldPosition(*s, e).x : 0.0; },
          "the first such child's world position, x");
    watch("lvl_child_z", [src, firstChild] { const EntityId e = firstChild(); Scene* s = src(); return e && s ? worldPosition(*s, e).z : 0.0; },
          "the first such child's world position, z");
    c.addCommand("respawn", "restart the current level: player to its start, items and monsters back",
                 [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (s->levelHooks.respawn) s->levelHooks.respawn(*s); // a fresh start: nothing carries over
                     s->flags.clear();                                       // quests, cleared dungeons: the world forgets
                     enterLevel(*s, s->world.name, "start");
                     out += "ok\n";
                 });
    c.addCommand("spawn", "spawn <prefab> [distance=2]: create a prefab in front of the player",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2) {
                         out += "usage: spawn <prefab> [distance]\n";
                         return;
                     }
                     if (!s->player) return;
                     const glm::vec3 at = inFront(*s, a.size() > 2 ? std::stof(a[2]) : 2.0f);
                     const EntityId e = s->prefabs.create(a[1], at);
                     if (e == kNoEntity) {
                         out += "unknown prefab; try:";
                         for (auto n : s->prefabs.list()) out += std::format(" {}", n);
                         out += "\n";
                         return;
                     }
                     if (s->levelHooks.afterSpawn) s->levelHooks.afterSpawn(*s);
                     if (s->registry.has<SpriteVisual>(e)) {
                         s->registry.add<LitTint>(e, {sampleGridLight(s->world.map, s->world.lighting, at + glm::vec3(0, 0.5f, 0))});
                     }
                     out += std::format("spawned {} #{} at ({:.1f}, {:.1f})\n", a[1], e, at.x, at.z);
                 });
    c.addCommand("flag", "flag [name]: list world flags, or set one (e.g. cleared:crypt)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() > 1) s->flags.insert(a[1]);
                     for (const std::string& f : s->flags) out += f + "\n";
                 });
    c.addCommand("area_stream", "area_stream load|unload [area]: run the area streaming hooks (area_entities.h) on an area, the player's by default",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     const InArea* here = s->registry.get<InArea>(s->playerEntity);
                     const int area = a.size() > 2 ? std::stoi(a[2]) : here ? here->area : -1;
                     if (a.size() < 2 || area < 0 || area >= static_cast<int>(s->world.areas.areas.size())) {
                         out += std::format("{} areas; player in area {}\n", s->world.areas.areas.size(), here ? here->area : -1);
                         return;
                     }
                     if (a[1] == "unload") onAreaUnloaded(*s, area);
                     else {
                         const nlohmann::json doc = nlohmann::json::parse(s->world.source, nullptr, false);
                         onAreaLoaded(*s, area, doc.is_object() ? doc.value("entities", nlohmann::json::array()) : nlohmann::json::array());
                     }
                     out += std::format("area {}: {}\n", area, a[1]);
                 });
}

void storyCommands(const SceneSource& src) {
    Console& c = console();
    c.addCommand("cutscene", "cutscene <name> | stop: play assets/cutscenes/<name>.json, or end the one playing",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2) {
                         out += cutsceneActive() ? std::format("{} (step {})\n", cutsceneName(), cutsceneStep()) : "none\n";
                         return;
                     }
                     if (a[1] == "stop") {
                         stopCutscene(*s);
                         out += "ok\n";
                         return;
                     }
                     if (!s->player) return;
                     takeControl(*s);
                     std::string why;
                     out += playCutscene(*s, a[1], activeCamera(*s), why) ? "ok\n" : why + "\n";
                 });
    c.addCommand("errand", "errand <kind> <what> | stop: let the bot do it (built in: visit <npc>, enter <level>; the game adds its own)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() == 2 && a[1] == "stop") {
                         stopErrand(*s, "stopped");
                         out += "stopped\n";
                         return;
                     }
                     if (a.size() < 3) {
                         out += std::format("{} {} {}: {}\n", s->errand.active ? "active" : "idle", s->errand.kind, s->errand.what, s->errand.result);
                         return;
                     }
                     std::string error;
                     out += startErrand(*s, a[1], a[2], error) ? "started\n" : error + "\n";
                 });
    c.addCommand("quests", "show the quest journal", [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
        out += s->quests ? questJournal(*s, *s->quests) : "no quests loaded\n";
    });
    c.addCommand("say", "say <text>: print a line in the HUD message log", [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
        if (s->say) s->say(joined(a, 1));
        out += "ok\n";
    });
}

void viewCommands(const SceneSource& src) {
    Console& c = console();
    c.addCommand("noclip", "toggle flying through walls (N)", [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
        if (!s->player) return;
        s->player->setNoclip(!s->player->noclip());
        out += s->player->noclip() ? "noclip on\n" : "noclip off\n";
    });
    c.addCommand("cam_look", "cam_look yaw pitch (degrees; yaw 0 = north/-Z, 90 = west/-X): the active camera at once (a game's "
                             "own rule may snap it: Squadfare's 8 directions), the body faces the yaw",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 3 || !s->player) {
                         out += "usage: cam_look yaw pitch\n";
                         return;
                     }
                     const float yaw = std::stof(a[1]), pitch = std::stof(a[2]);
                     if (s->activeCamera != kNoEntity) {
                         s->player->lookAngles(yaw, 0.0f); // the body faces the yaw
                         aimActiveCamera(*s, yaw, pitch, 0.0f);
                     } else {
                         s->player->lookAngles(yaw, pitch);
                     }
                     out += "ok\n";
                 });
    c.addCommand("look", "what the crosshair is on (the game says: an exhibit's label, a use prompt)",
                 [src](const Console::Args&, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     const std::string t = s->lookText ? s->lookText(*s) : std::string();
                     out += t.empty() ? "nothing" : t;
                 });
    c.addCommand("flash", "flash [entity|player] [seconds=0.15]: draw an entity's sprite white for a while (the hit flash)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     const EntityId e = (a.size() < 2 || a[1] == "player") ? s->playerEntity : static_cast<EntityId>(std::stoul(a[1]));
                     if (!s->registry.has<Transform>(e)) {
                         out += "no such entity\n";
                         return;
                     }
                     flash(*s, e, a.size() > 2 ? std::stof(a[2]) : 0.15f);
                     out += "ok\n";
                 });
    watch("flash_player", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        const Flash* f = s->registry.get<Flash>(s->playerEntity);
        return f ? static_cast<double>(f->time) : 0.0;
    }, "seconds the player's hit flash has left (0: not flashing)");
    watch("r_flashed_sprites", [src]() -> double { Scene* s = src(); if (!s) return 0.0; return s->renderer ? static_cast<double>(s->renderer->lastFrameStats().flashedSprites) : 0.0; },
          "sprites drawn white (a hit flash) last frame");
    const auto stat = [src](auto pick) {
        return [src, pick]() -> double { Scene* s = src(); return s && s->renderer ? static_cast<double>(pick(s->renderer->lastFrameStats())) : 0.0; };
    };
    watch("r_sprites", stat([](const RenderStats& r) { return r.sprites; }), "sprites drawn by the sprites stage last frame (A3: trees, props, anything not on the smooth sprites stage)");
    watch("r_smooth_sprites", stat([](const RenderStats& r) { return r.smoothSprites; }), "sprites drawn on the smooth sprites stage last frame (agents and their shadows)");
    watch("r_player_x", stat([](const RenderStats& r) { return r.trackedAt.x; }), "the player on the smooth sprites stage, picture pixels from the left (fractional: smooth while moving, on the texels at rest)");
    watch("r_player_y", stat([](const RenderStats& r) { return r.trackedAt.y; }), "the player on the smooth sprites stage, picture pixels from the bottom");
    watch("r_player_pixels", stat([](const RenderStats& r) { return r.trackedPixels; }), "window pixels the player (legs, torso, shadow) covered on the smooth sprites stage, a few frames late: drops when the world hides it");
    watch("r_smooth_layer_w", stat([](const RenderStats& r) { return r.smoothLayerSize.x; }), "the smooth sprites stage's target width, window pixels");
    watch("r_smooth_layer_h", stat([](const RenderStats& r) { return r.smoothLayerSize.y; }), "the smooth sprites stage's target height, window pixels");
    watch("r_probe_depth", stat([](const RenderStats& r) { return r.trackedDepth; }), "probe: the player's point's depth as the smooth sprites stage computes it (0..1)");
    watch("r_probe_scene", stat([](const RenderStats& r) { return r.sceneDepthAtTracked; }), "probe: the world frame's depth at the player's point's texel (0..1)");
    watch("r_probe_tx", stat([](const RenderStats& r) { return r.trackedTexel.x; }), "probe: that texel, x");
    watch("r_probe_ty", stat([](const RenderStats& r) { return r.trackedTexel.y; }), "probe: that texel, y (from the bottom)");
    watch("r_world_x", stat([](const RenderStats& r) { return r.worldOriginAt.x; }), "the world's origin on the picture with the smooth sprites stage's mapping, pixels from the left");
    watch("r_world_y", stat([](const RenderStats& r) { return r.worldOriginAt.y; }), "the world's origin on the picture, pixels from the bottom");
    c.addCommand("wireframe", "toggle drawing the world as lines (F2 > View > Wireframe)", [](const Console::Args&, std::string& out) {
        CVar* v = cvars().find("r_wireframe");
        if (!v) return;
        cvars().set("r_wireframe", v->asBool() ? "0" : "1");
        out += std::format("wireframe {}\n", v->asBool() ? "ON" : "OFF");
    });
}

void rigCommands(const SceneSource& src) {
    Console& c = console();
    c.addCommand("rig_spawn", "rig_spawn <model.bbmodel> [clip]: an animated model 3 m in front of the player (clip loops)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 2 || !s->player) {
                         out += "usage: rig_spawn <model.bbmodel> [clip]\n";
                         return;
                     }
                     const glm::vec3 at = inFront(*s, 3.0f);
                     const float yaw = glm::degrees(s->player->camera().yaw) + 180.0f; // facing the player
                     const EntityId e = s->registry.create();
                     s->registry.add<Name>(e, {"rig"});
                     s->registry.add<Transform>(e, {at, yaw});
                     if (!setRig(*s, e, a[1])) {
                         s->registry.destroy(e);
                         out += std::format("cannot load {} (see the log)\n", a[1]);
                         return;
                     }
                     setLastRig(e);
                     if (a.size() > 2 && !playClip(*s, e, a[2], {.loop = Loop::Loop, .fade = 0.0f})) out += std::format("no clip '{}'\n", a[2]);
                     out += std::format("spawned rig #{} at ({:.1f}, {:.1f}, {:.1f}) clips:{}\n", e, at.x, at.y, at.z, clipList(*s, e));
                 });
    c.addCommand("rig_play", "rig_play <clip> [once|loop|hold] [speed]: play a clip on the nearest rig ('stop' stops it)",
                 [src](const Console::Args& a, std::string& out) { Scene* s = src(); if (!s) return void(out += "no scene is running\n");
                     const EntityId e = s->player ? nearestRig(*s) : kNoEntity;
                     if (e == kNoEntity) {
                         out += "no rig in the level\n";
                         return;
                     }
                     if (a.size() < 2) {
                         const Animator* an = s->registry.get<Animator>(e);
                         out += std::format("rig #{}: {} t={:.2f}\n", e, an && !an->clip.empty() ? an->clip : "(none)", an ? an->player.time() : 0.0f);
                         return;
                     }
                     if (a[1] == "stop") {
                         stopClip(*s, e);
                         out += "stopped\n";
                         return;
                     }
                     ClipOptions o;
                     if (a.size() > 2) {
                         if (a[2] == "once") o.loop = Loop::Once;
                         else if (a[2] == "loop") o.loop = Loop::Loop;
                         else if (a[2] == "hold") o.loop = Loop::Hold;
                     }
                     if (a.size() > 3) o.speed = std::stof(a[3]);
                     if (!playClip(*s, e, a[1], o)) {
                         out += std::format("rig #{} has no clip '{}'; clips:{}\n", e, a[1], clipList(*s, e));
                         return;
                     }
                     setLastRig(e);
                     out += std::format("rig #{} plays {}\n", e, a[1]);
                 });
    watch("rig_count", [src]() -> double { Scene* s = src(); if (!s) return 0.0; return static_cast<double>(s->registry.count<RigVisual>()); }, "animated models (rigs) in the level");
    watch("rig_time", [src]() -> double { Scene* s = src(); if (!s) return 0.0;
        const Animator* a = s->registry.get<Animator>(lastRig());
        return a && a->player.clip() ? static_cast<double>(a->player.time()) : -1.0;
    }, "clip time (s) of the rig last spawned or played on (-1 none)");
    watch("rig_finished", [src]() -> double { Scene* s = src(); if (!s) return 0.0; return clipFinished(*s, lastRig()) ? 1.0 : 0.0; }, "1 when the rig last played on has no clip running");
    watch("rig_events", [] { return static_cast<double>(rigEventsFired()); }, "clip events fired since start (all animators)");
}

} // namespace

void registerSceneCommands(Scene& scene, std::string_view gameDocIntro) {
    registerSceneCommands([s = &scene] { return s; }, gameDocIntro);
}

void registerSceneCommands(SceneSource source, std::string_view gameDocIntro) {
    levelCommands(source);
    storyCommands(source);
    viewCommands(source);
    rigCommands(source);
    tweakCommands(source);
    registerBrainTraceCommands(source); // brain_track, brain_trace, brain_tree, brain_node
    console().addCommand("doc_commands", "doc_commands [file]: write every command and setting to a Markdown file",
                         [intro = std::string(gameDocIntro)](const Console::Args& a, std::string& out) {
                             const std::string path = a.size() > 1 ? a[1] : "COMMANDS.md";
                             out += writeCommandDoc(path, intro) ? std::format("wrote {}\n", path) : std::format("cannot write {}\n", path);
                         });
}

} // namespace dangine
