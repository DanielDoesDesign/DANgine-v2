#include <dangine/editor/asset_picker.h>
#include <dangine/editor/asset_viewer.h>
#include <dangine/editor/audio_player.h>
#include <dangine/editor/editor_commands.h>
#include <dangine/editor/editor_look.h>
#include <dangine/editor/level_files.h>
#include <dangine/editor/mockup.h>
#include <dangine/editor/entity_tab.h>
#include <dangine/editor/studio_workspace.h>
#include <dangine/levels.h>
#include <dangine/ui_preview.h>

#include <glm/trigonometric.hpp>

#include <dangine/dangine.h>
#include <dangine/player.h>

#include <format>

namespace dangine {

void registerEditorCommands(Editor& editor) {
    Editor* ed = &editor;
    editor.registerTweakBakeCommands();
    registerAudioPlayerCommands(); // ed_audio
    registerAssetViewerCommands(); // ed_asset
    registerAssetPickerCommands(); // ed_pick
    registerMockupCommands();      // ed_mockup
    registerEntityTab();           // the studio's Entity tab, ed_entity
    // The editor is blocked where no level runs (a menu, a loading screen): its watches read 0 there.
    const auto watch = [ed](std::string_view name, std::function<double()> get, std::string_view description) {
        dangine::watch(name, [ed, get = std::move(get)] { return ed->hasScene() ? get() : 0.0; }, description);
    };
    watch("ed_paint_ms", [ed] { return static_cast<double>(ed->paintMs()); }, "ms the editor spent drawing its Blend2D views last frame");
    watch("ed_paints", [ed] { return static_cast<double>(ed->paints()); }, "Blend2D views redrawn last frame");
    watch("ed_tree_builds", [ed] { return static_cast<double>(ed->treeBuilds()); }, "scene tree rebuilds so far (only when entities, components or parents change)");
    watch("ed_active", [ed] { return ed->active() ? 1.0 : 0.0; }, "1 while the level editor is on");
    watch("ed_profile", [] { return editorLookDockedLaptop(); }, "editor: the bar's look profile switch, 0 Docked, 1 Laptop (-1: no profiles of those names)");
    watch("ed_light", [] { return editorLookLight() ? 1.0 : 0.0; }, "editor: 1 while its look is light (the bar's Light / Dark switch, or a light theme)");
    watch("ed_selected", [ed] { return static_cast<double>(ed->selected()); }, "editor: selected entity index (-1 none)");
    watch("ed_tab", [ed] { return static_cast<double>(ed->studioTab()); }, "editor: the studio's tab (0 Level, 1 Tables, 2 UI, 3 Effects, 4 Assets, 5 AI, 6 Design, 7 Weapons, 8 Playground, 9 Agents, 10 Entity)");
    console().addCommand("ed_tab", "ed_tab [level|ui|effects|design|tables|agents|weapons|ai|assets|playground|entity]: show or switch the studio's tab (audio: the Assets tab, where the player is; brain and mockup: the old names of ai and design)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) {
                                 using T = Editor::StudioTab;
                                 ed->setStudioTab(a[1] == "tables" ? T::Tables : a[1] == "ui" ? T::Ui : a[1] == "effects" ? T::Effects : a[1] == "audio" || a[1] == "assets" ? T::Assets : a[1] == "ai" || a[1] == "brain" ? T::Ai : a[1] == "design" || a[1] == "mockup" ? T::Design : a[1] == "weapons" ? T::Weapons : a[1] == "playground" ? T::Playground : a[1] == "agents" ? T::Agents : a[1] == "entity" ? T::Entity : T::Level);
                             }
                             static const char* kNames[] = {"level", "tables", "ui", "effects", "assets", "ai", "design", "weapons", "playground", "agents", "entity"};
                             out += std::format("tab {}\n", kNames[static_cast<int>(ed->studioTab())]);
                         });
    console().addCommand("ed_select", "ed_select <entity>: select an entity as a click in the view would (a level one as its entry, a spawned one in the scene tree)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (a.size() < 2) return void(out += "usage: ed_select <entity>\n");
                             const EntityId e = static_cast<EntityId>(std::strtoul(a[1].c_str(), nullptr, 10));
                             out += ed->selectEntity(e) ? std::format("selected {}\n", e) : std::format("no entity {}\n", e);
                         });
    console().addCommand("ed_effects", "ed_effects: the studio's Effects tab: the effect open, its emitters, the preview",
                         [](const Console::Args&, std::string& out) {
                             const StudioWorkspace* fx = studioWorkspace("Effects");
                             out += fx && fx->describe ? fx->describe() : std::string("no effects editor in this game\n");
                         });
    console().addCommand("ed_weapons", "ed_weapons: the studio's Weapons tab: the gun open, its points and links, the bench",
                         [](const Console::Args&, std::string& out) {
                             const StudioWorkspace* ws = studioWorkspace("Weapons");
                             out += ws && ws->describe ? ws->describe() : std::string("no weapons tab in this game\n");
                         });
    watch("env_hour", [ed] { return static_cast<double>(ed->scene().world.hour); }, "the day/night cycle's hour now (0..24; the Lighting panel)");
    watch("env_lights", [ed] { return static_cast<double>(ed->scene().world.view.shownLights); }, "point and spot lights on the lit meshes last frame (the nearest 32)");
    watch("env_daylight", [ed] { return static_cast<double>(ed->scene().world.daylight); }, "the day/night cycle's daylight: 1 day, 0 night");
    console().addCommand("env_hour", "env_hour [h]: show or set the day/night cycle's hour now (this run; the level's start: the Lighting panel)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (!ed->hasScene()) return void(out += "no level\n");
                             World& w = ed->scene().world;
                             if (a.size() > 1) w.hour = std::fmod(std::max(0.0f, std::stof(a[1])), 24.0f);
                             out += std::format("hour {:.2f}  daylight {:.2f}  cycle {}\n", w.hour, w.daylight, w.environment.cycle.on ? "on" : "off");
                         });
    console().addCommand("ed_env", "ed_env: the open level's environment (the Lighting panel): its own or the game's, and what the scene shows",
                         [ed](const Console::Args&, std::string& out) {
                             if (!ed->hasScene()) return void(out += "no level\n");
                             const Environment e = ed->levelEnvironment();
                             const auto v = [](const glm::vec3& c) { return std::format("{:.3f} {:.3f} {:.3f}", c.x, c.y, c.z); };
                             out += std::format("ambient {}  sun {}  to sun {}\n", v(e.light.ambient), v(e.light.sunColor), v(e.light.toSun));
                             out += std::format("fog {} {} {:.1f}..{:.1f}  sky {} top {} horizon {} bottom {}\n", e.fog ? "on" : "off", v(e.fogColor),
                                                e.fogStart, e.fogEnd, e.sky ? "on" : "off", v(e.skyTop), v(e.skyHorizon), v(e.skyBottom));
                             const LevelView& view = ed->scene().world.view;
                             out += std::format("scene: ambient {}  fog in ortho {}  backdrop {}  environment-lit {}\n", v(view.light.ambient),
                                                view.fog.inOrtho ? 1 : 0, view.sky && view.sky->backdrop ? 1 : 0, view.environmentLit ? 1 : 0);
                         });
    console().addCommand("ed_cursor", "ed_cursor: the 3D view's cursor ray (origin, direction), what it hits, the editor's state and its ghost",
                         [ed](const Console::Args&, std::string& out) { out += ed->hasScene() ? ed->cursorText() : std::string("no level\n"); });
    console().addCommand("ed_place", "ed_place <prefab>: pick a prefab as a click in a Place panel does (the ghost follows the cursor; a click places it)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (!ed->hasScene() || a.size() < 2) return void(out += "usage: ed_place <prefab>\n");
                             out += ed->toPlace(a[1]) ? "placing " + a[1] + "\n" : "no prefab '" + a[1] + "'\n";
                         });
    console().addCommand("ed_levels", "ed_levels: the level files the studio's Open level dialog lists (name, title, kind, size)",
                         [](const Console::Args&, std::string& out) {
                             for (const LevelInfo& l : listLevels())
                                 out += std::format("{}  \"{}\"  {}  {}\n", l.name, l.title, l.kind, l.dims.empty() ? "-" : l.dims);
                         });
    console().addCommand("ed_new_level", "ed_new_level <name> [title] [w h]: File > New level: write a level of the game's format and open it (w h: its size fields, as the world size; an existing file is kept)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (a.size() < 2 || !validLevelName(a[1])) return void(out += "usage: ed_new_level <name: a-z, 0-9, _> [title] [w h]\n");
                             if (levelExists(a[1])) return void(out += levelFileName(a[1]) + " exists\n");
                             nlohmann::ordered_json meta = nlohmann::ordered_json::object();
                             if (a.size() > 2) meta["title"] = a[2];
                             for (const LevelMetaField& f : levelFiles().meta) // the size fields: given, or the game's start
                                 if (f.kind == LevelMetaField::Kind::Size)
                                     meta[f.key] = a.size() > 4 ? nlohmann::ordered_json{std::max(1, std::atoi(a[3].c_str())), std::max(1, std::atoi(a[4].c_str()))}
                                                            : nlohmann::ordered_json{f.initialSize.first, f.initialSize.second};
                             out += ed->newLevel(a[1], meta) ? "wrote " + levelFileName(a[1]) + ": opening it\n" : "could not write " + levelFileName(a[1]) + "\n";
                         });
    console().addCommand("ed_ui", "ed_ui [panel]: the panel the studio's UI tab shows (lists them)",
                         [ed](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) ed->setUiPanel(a[1]);
                             const UiPreview* p = uiPreview();
                             if (!p) return void(out += "no UI library in this game\n");
                             for (const std::string& n : p->panels()) out += (n == ed->uiPanel() ? "* " : "  ") + n + "\n";
                             if (p->describe) out += p->describe();
                         });
    watch("ed_tree_entity", [ed] { return static_cast<double>(ed->treeEntity()); }, "editor: the spawned entity picked in the scene tree (0 none)");
    watch("ed_entities", [ed] { return static_cast<double>(ed->entityCount()); }, "editor: entities in the level document");
    watch("ed_blocks", [ed] { return static_cast<double>(ed->blockCount()); }, "editor: blockout shapes in the document");
    watch("ed_hover", [ed] { return ed->hoverEntity() == kNoEntity ? -1.0 : static_cast<double>(ed->hoverEntity()); }, "editor: the entity the cursor is on in the 3D view (Select; -1 none)");
    watch("ed_cursor_x", [ed] { const auto p = ed->cursorPoint(); return p ? static_cast<double>(p->x) : -1.0e6; }, "editor: where the cursor's ray meets the level in the 3D view, x (-1e6 off the view)");
    watch("ed_cursor_z", [ed] { const auto p = ed->cursorPoint(); return p ? static_cast<double>(p->z) : -1.0e6; }, "editor: where the cursor's ray meets the level in the 3D view, z");
    watch("ed_gizmo_hover",[ed] { return static_cast<double>(ed->gizmoHover()); }, "editor: gizmo handle aimed at (-1 none, 0-2 axes, 3 ring, 4-6 move planes: 5 the floor)");
    watch("ed_gizmo_drag", [ed] { return static_cast<double>(ed->gizmoDragged()); }, "editor: gizmo handle being dragged (-1 none)");
    watch("ed_sel_x", [ed] { return static_cast<double>(ed->selectionPos().x); }, "editor: selected entry's position x");
    watch("ed_sel_y", [ed] { return static_cast<double>(ed->selectionPos().y); }, "editor: selected block's base y");
    watch("ed_sel_z", [ed] { return static_cast<double>(ed->selectionPos().z); }, "editor: selected entry's position z");
    watch("ed_sel_yaw", [ed] { return static_cast<double>(ed->selectionPos().w); }, "editor: selected entry's yaw (degrees)");
    watch("ed_sel_pitch", [ed] { const auto* it = ed->selectedEntry(); return it ? static_cast<double>(it->value("pitch", 0.0f)) : 0.0; }, "editor: selected entity / block pitch (degrees)");
    watch("ed_sel_roll", [ed] { const auto* it = ed->selectedEntry(); return it ? static_cast<double>(it->value("roll", 0.0f)) : 0.0; }, "editor: selected entity / block roll (degrees)");
    watch("ed_paused", [ed] { return ed->active() && ed->paused() ? 1.0 : 0.0; }, "editor: the studio's 3D view is not focused, so the world is paused (and the engine idles)");
    watch("ed_aim3d", [ed] { return ed->aiming3D() ? 1.0 : 0.0; }, "editor studio: the 3D view holds the mouse");
    watch("ed_looking", [ed] { return ed->looking() ? 1.0 : 0.0; }, "editor: right click held, the mouse looks and WASD fly");
    watch("ed_focus3d", [ed] { return ed->viewFocused() ? 1.0 : 0.0; }, "editor studio: the 3D view has the keys (clicked; Enter: full window)");
    watch("ed_studio", [ed] { return ed->active() && ed->studio() ? 1.0 : 0.0; }, "editor: the studio (menu bar, four views) is up");
    watch("ed_key_capture", [ed] { return static_cast<double>(ed->keyCapture()); }, "editor: the binding waiting for a key in Settings > Editor / Game controls (-1 none)");
    watch("ed_right_hold", [] { return Editor::rightClickHolds() ? 1.0 : 0.0; }, "editor in game: right click is held to look (else it toggles the cursor)");
    watch("ed_flying", [ed] { return ed->flying() ? 1.0 : 0.0; }, "editor: the 3D view's camera flies (the fly key)");
    watch("ed_sim", [ed] { return static_cast<double>(ed->simState()); }, "editor: the game's simulation: 0 stopped, 1 paused, 2 running");
    watch("ed_scene_full", [ed] { const ScreenRect a = ed->sceneArea(); return a.w <= 0.0f || a.h <= 0.0f ? 1.0 : 0.0; },
          "editor: the scene has the whole window (Quick Edit always; the studio puts it in its 3D window)");
    watch("ed_view", [ed] { return static_cast<double>(ed->view().mode()); }, "editor: the 3D view's camera mode (0 the game's view, 1 fly, 2 iso)");
    watch("ed_on_rig", [ed] { return ed->hasScene() && ed->view().onRig(ed->scene()) ? 1.0 : 0.0; }, "editor: the iso view hangs on the editor's rig (1)");
    watch("ed_cam_x", [ed] { return ed->viewCamera().position.x; }, "editor: the 3D view's camera position, x");
    watch("ed_cam_y", [ed] { return ed->viewCamera().position.y; }, "editor: the 3D view's camera position, y");
    watch("ed_cam_z", [ed] { return ed->viewCamera().position.z; }, "editor: the 3D view's camera position, z");
    watch("ed_cam_yaw", [ed] { return glm::degrees(ed->viewCamera().yaw); }, "editor: the 3D view's camera yaw, degrees");
    watch("ed_sel_scale", [ed] { return static_cast<double>(ed->selectionScale()); }, "editor: selected entity's scale (x)");
    watch("ed_storey", [ed] { return static_cast<double>(ed->storey()); }, "editor: the storey Wall, Floor and the shape tools work on");
    watch("ed_storeys", [ed] { return static_cast<double>(ed->storeyCount()); }, "editor: storeys in the level");
    watch("ed_help", [ed] { return ed->helpOpen() ? 1.0 : 0.0; }, "editor: the F1 help window is open");
    watch("ed_dirty",[ed] { return ed->dirty() ? 1.0 : 0.0; }, "editor: unsaved edits");
    watch("ed_ground", [ed] {
        if (!ed->hasScene() || !ed->scene().player) return 0.0; // no level (a menu)
        const glm::vec3 p = ed->scene().player->body().position;
        return ed->scene().world.terrain ? static_cast<double>(ed->scene().world.terrain->heightAt(p.x, p.z)) : 0.0;
    }, "terrain height under the player (m; 0 underground)");
    watch("ed_quick_shown", [ed] {
        double n = 0;
        for (const std::string& id : ed->quickItems()) n += ed->quickShown(id) ? 1.0 : 0.0;
        return n;
    }, "editor: Quick Edit's panels shown (Panels; ed_quick)");
    console().addCommand("ed_quick", "ed_quick [<id> 0|1]: Quick Edit's panels (the bar's Panels), * shown; or show / hide one",
                         [ed](const Console::Args& a, std::string& out) {
                             const std::vector<std::string> ids = ed->quickItems();
                             if (a.size() >= 3) {
                                 if (std::find(ids.begin(), ids.end(), a[1]) == ids.end()) return void(out += "no panel " + a[1] + "\n");
                                 ed->setQuickShown(a[1], a[2] != "0");
                             }
                             for (const std::string& id : ids) out += (ed->quickShown(id) ? "* " : "  ") + id + "\n";
                         });
    console().addCommand("ed_workspace", "ed_workspace [<name>|save <name>|delete <name>]: the studio's workspaces (* current); switch to one, save the layout as one, or delete one",
                         [ed](const Console::Args& a, std::string& out) {
                             const auto rest = [&](std::size_t from) {
                                 std::string s;
                                 for (std::size_t i = from; i < a.size(); ++i) s += (s.empty() ? "" : " ") + a[i];
                                 return s;
                             };
                             if (a.size() >= 3 && a[1] == "save") out += ed->saveWorkspace(rest(2)) ? "saved\n" : "could not save " + rest(2) + "\n";
                             else if (a.size() >= 3 && a[1] == "delete") out += ed->removeWorkspace(rest(2)) ? "deleted\n" : "no workspace " + rest(2) + "\n";
                             else if (a.size() >= 2) out += ed->switchWorkspace(rest(1)) ? "switching to " + rest(1) + "\n" : "no workspace " + rest(1) + "\n";
                             for (const std::string& w : ed->workspaces()) out += (w == ed->workspace() ? "* " : "  ") + w + "\n";
                         });
    console().addCommand("edit",
                 "edit [on|off|tool <name>|select <i>|nudge <dx> <dz>|parent [<i>]|rotate <deg>|delete|dup|place <prefab> <x> <z> [yaw]|"
                 "paint wall|floor <col> <row>|sculpt <x> <z> <h>|block <x> <y> <z> [yaw]|selblock <i>|raise <dy>|grow <n> [n|s|e|w]|storey [n|add [height]]|bounds|undo|redo|save [name]|aim]: "
                 "the level editor",
                 [ed](const Console::Args& a, std::string& out) {
                     const std::string what = a.size() > 1 ? a[1] : "on";
                     const auto f = [&](std::size_t i) { return a.size() > i ? std::stof(a[i]) : 0.0f; };
                     std::string why;
                     if (what == "on") {
                         if (!ed->active() && !ed->begin(why)) out += "cannot edit: " + why + "\n";
                     } else if (what == "off") {
                         if (ed->active()) ed->end();
                     } else if (!ed->active()) {
                         out += "not editing (edit on)\n";
                         return;
                     } else if (const unsigned m = what == "block" || what == "selblock" || what == "raise" ? edmod::Blocks
                                                   : what == "paint" || what == "height" || what == "slope" || what == "chamfer" ||
                                                             what == "storey" || what == "grow" ? edmod::GridTools
                                                   : what == "sculpt" ? edmod::Sculpt : 0u;
                                m && !ed->has(m)) {
                         out += "edit " + what + ": that editor module is not on in this game\n";
                     } else if (what == "tool" && a.size() > 2) {
                         if (!ed->setTool(a[2], &why)) out += why + "\n";
                     } else if (what == "select") ed->select(static_cast<int>(f(2)));
                     else if (what == "selblock") ed->selectBlock(static_cast<int>(f(2)));
                     else if (what == "block" && a.size() > 4) ed->placeBlock({f(2), f(3), f(4)}, f(5));
                     else if (what == "raise") ed->raise(f(2));
                     else if (what == "nudge") ed->nudge({f(2), f(3)});
                     else if (what == "parent") ed->parentSelection(a.size() > 2 ? static_cast<int>(f(2)) : -1);
                     else if (what == "rotate") ed->rotate(f(2));
                     else if (what == "delete") ed->remove();
                     else if (what == "dup") ed->duplicate();
                     else if (what == "place" && a.size() > 4) ed->place(a[2], {f(3), ed->floorAt({f(3), f(4)}), f(4)}, f(5));
                     else if (what == "paint" && a.size() > 4) ed->paint({static_cast<int>(f(3)), static_cast<int>(f(4))}, a[2] == "wall");
                     else if (what == "sculpt") ed->sculpt({f(2), f(3)}, f(4));
                     else if (what == "height" && a.size() > 4) ed->shapeCommand("height", {static_cast<int>(f(2)), static_cast<int>(f(3))}, f(4), a.size() > 5 && a[5] == "ceiling");
                     else if (what == "slope" && a.size() > 5) {
                         ed->shapeCommand("slope", {static_cast<int>(f(2)), static_cast<int>(f(3))}, a.size() > 6 ? f(6) : -0.5f);
                         ed->shapeCommand("slope", {static_cast<int>(f(4)), static_cast<int>(f(5))}, a.size() > 6 ? f(6) : -0.5f);
                     } else if (what == "chamfer" && a.size() > 4) ed->shapeCommand("chamfer:" + a[4], {static_cast<int>(f(2)), static_cast<int>(f(3))}, 0.0f);
                     else if (what == "storey") { // edit storey [n | add [height]]
                         if (a.size() > 2 && a[2] == "add") ed->addStorey(f(3));
                         else if (a.size() > 2) ed->setStorey(static_cast<int>(f(2)));
                         out += ed->status() + "\n";
                     }
                     else if (what == "grow") ed->grow(static_cast<int>(f(2)), a.size() > 3 ? a[3][0] : 0);
                     else if (what == "start") { // edit start [x z [yaw]]: the player start (no args: below the camera)
                         const Camera& cam = ed->viewCamera();
                         glm::vec3 at = cam.position;
                         if (a.size() > 3) at = {f(2), 0.0f, f(3)};
                         else if (const auto down = ed->castRay(cam.position, {0.0f, -1.0f, 0.0f}, 200.0f)) at = down->point;
                         const float yaw = a.size() > 4 ? f(4) : glm::degrees(cam.yaw);
                         if (!ed->setPlayerStart(at, yaw)) out += ed->status() + "\n";
                         if (const auto s = ed->playerStart())
                             out += std::format("start {:.2f} {:.2f} {:.2f} yaw {:.0f}\n", s->position.x, s->position.y, s->position.z, s->yawDeg);
                     }
                     else if (what == "undo") ed->undo();
                     else if (what == "redo") ed->redo();
                     else if (what == "save") {
                         std::string msg;
                         ed->save(a.size() > 2 ? a[2] : "", msg);
                         out += msg + "\n";
                     } else if (what == "aim") {
                         const Camera& cam = ed->viewCamera();
                         const auto hit = ed->castRay(cam.position, cam.forward());
                         out += std::format("entity {} block {}\n", ed->pickEntity(cam.position, cam.forward()),
                                           ed->pickBlock(cam.position, cam.forward()));
                         if (hit) out += std::format("hit {:.2f} {:.2f} {:.2f} tile {} {} wall {}\n", hit->point.x, hit->point.y,
                                                     hit->point.z, hit->tile.x, hit->tile.y, hit->wall ? 1 : 0);
                     }
                     ed->flush(); // tests see the rebuilt level at once
                     if (what == "bounds" || what == "grow" || what == "paint") out += ed->bounds() + "\n";
                     out += std::format("editing {} selected {} entities {} dirty {}\n", ed->active() ? 1 : 0,
                                        ed->selected(), ed->entityCount(), ed->dirty() ? 1 : 0);
                 });
}

} // namespace dangine
