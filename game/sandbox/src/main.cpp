// Sandbox game: an overworld with a crypt that leads down into a dungeon, playable by
// keyboard/mouse or over MCP. Level objects are entities built from components
// (components.h) by prefabs (prefabs.cpp), driven by systems (systems.cpp); levels are data
// files loaded by levels.cpp.
#include <dangine/chunk_entities.h>
#include <dangine/editor/area_view.h>
#include <dangine/editor/chunk_view.h>
#include "game_context.h"
#include <dangine/area_cull.h>
#include <dangine/chunk_stream.h>
#include <dangine/area_stream.h>
#include <dangine/area_entities.h>
#include "hud.h"
#include <dangine/dialogue.h>
#include "game_errands.h"
#include <dangine/errands.h>
#include "game_bindings.h"

#include <dangine/core_systems.h>
#include <dangine/chunk_render.h>
#include "doors.h"
#include "dungeon_gates.h"
#include <dangine/editor/editor.h>
#include "game_editor.h"
#include "gallery.h"
#include "game_data.h"
#include <dangine/command_doc.h>
#include "commands_intro.h"
#include <dangine/menu.h>
#include <dangine/settings.h>
#include <dangine/sleep.h>
#include "loot.h"
#include "prefabs.h"

#include <functional>
#include <set>
#include <dangine/files.h>
#include <dangine/levels.h>
#include <dangine/player.h>
#include "prefabs.h"
#include "progression.h"
#include <dangine/quests.h>
#include "rigs.h"
#include <dangine/conversation.h>
#include <dangine/cutscene.h>
#include "sandbox_tools.h"
#include <dangine/editor/data_tables_window.h>
#include "systems.h"
#include <dangine/editor/thumbnails.h>
#include "town.h"
#include "weapons.h"

#include <dangine/dangine.h>
#include <nlohmann/json.hpp>

#include <cctype>
#include <chrono>
#include <format>

namespace {

class Sandbox final : public dangine::App {
public:
    explicit Sandbox(bool launcher) : launcher_(launcher) {}

    bool onInit(dangine::Renderer& renderer) override {
        using namespace dangine;
        testPattern_ = cvars().add("sb_test_pattern", "0", "sandbox: show the diagnostic pattern instead of the level");
        mouseSensitivity_ = cvars().add("sb_mouse_sens", "0.0025", "sandbox: radians per mouse pixel");
        showHud_ = cvars().add("sb_hud", "1", "sandbox: draw the HUD and message log");
        showFps_ = cvars().add("sb_fps", "1", "sandbox: the frame rate in the HUD, bottom right");
        fov_ = cvars().add("sb_fov", "75", "sandbox: vertical field of view in degrees");
        invertY_ = cvars().add("sb_invert_y", "0", "sandbox: 1 = mouse up looks down");
        intro_ = cvars().add("sb_intro", "1", "sandbox: play the intro cutscene on New game");
        haze_ = cvars().add("r_haze", "1", "sandbox: 0 = no height haze or light scattering (distance fog stays)");
        lightBands_ = cvars().add("r_light_bands", "8", "sandbox: light and fog bands (0 = smooth)");
        cullStatics_ = cvars().add("r_cull", "1", "sandbox: skip level meshes (terrain chunks, dungeon parts, blocks) outside the view; 0 draws them all");
        brightness_ = cvars().add("r_brightness", "1.0", "sandbox: brightness of the 3D scene (gamma; 1 = as made, higher lifts the shadows)");
        registerGameBindings();
        dangine::registerSettings({ // the game's own rows: the Game group, first in the menu
            {.group = "Game", .label = "Show HUD", .kind = dangine::Setting::Kind::Toggle, .cvar = "sb_hud"},
            {.group = "Game", .label = "Show FPS", .kind = dangine::Setting::Kind::Toggle, .cvar = "sb_fps"}, // (the debug overlay: the editor's Editor controls)
        });
        god_ = cvars().add("sb_god", "0", "debug: nothing hurts the player");
        infiniteAmmo_ = cvars().add("sb_infinite_ammo", "0", "debug: arrows are not used up");
        freezeAI_ = cvars().add("sb_freeze_ai", "0", "debug: monsters stand still and do not attack");
        cvars().add("sb_charge", "1", "sandbox: hold the attack button to build power with weapons that charge (weapons.csv charge); 0 strikes at once");
        ctx_.cheats = {god_, infiniteAmmo_, freezeAI_};
        ctx_.scene.chunks = &chunks_;
        dangine::registerChunkStreamer(chunks_);
        // The instant path (every chunk at once) in the editor, and in test runs unless a scenario turns streaming on.
        if (const CVar* script = cvars().find("script_active"); launcher_ || (script && script->asBool())) cvars().set("ch_stream", "0");
        ctx_.scene.renderer = &renderer;
        ctx_.hud = &hud_;
        ctx_.scene.player = &player_;
        if (!dangine::loadQuests(quests_, "assets/quests.json")) dangine::log::warn("sandbox: no quests loaded");
        ctx_.scene.quests = &quests_;
        if (!dangine::loadConversations(conversations_, "assets/dialogue")) dangine::log::warn("sandbox: no assets/dialogue folder");
        ctx_.scene.conversations = &conversations_;
        dangine::registerConversationCommands(ctx_.scene);
        dangine::registerChunkRender(ctx_.scene);
        dangine::log::info("sandbox: {} quests", quests_.quests.size());
        if (!ctx_.assets.load(renderer, ctx_.scene.assets)) {
            log::error("sandbox: asset load failed");
            return true; // test pattern makes the problem visible
        }
        edLevel_ = cvars().add("ed_level", "test_room", "dangine-editor: the level it opens");
        dangine::registerAreaStream([this] { return launcher_ || editor_.active(); }); // the editor sees every area
        levelOk_ = enter(launcher_ ? edLevel_->value : "overworld", "start");
        if (!levelOk_ && launcher_) levelOk_ = enter("test_room", "start");
        player_.registerWatches();
        registerSandboxTools(player_, ctx_);
        dangine::registerAreaView(ctx_.scene); // r_show_areas, the areas command
        dangine::registerChunkView();    // r_show_chunks
        dangine::registerDataTablesCommands(gameDataSource());
        watch("sb_gems", [this] {
            const Inventory* inv = ctx_.scene.registry.get<Inventory>(ctx_.scene.playerEntity);
            return inv ? static_cast<double>(inv->gems) : 0.0;
        }, "gems picked up");
        watch("sb_hp", [this] {
            const Health* h = ctx_.scene.registry.get<Health>(ctx_.scene.playerEntity);
            return h ? static_cast<double>(h->hp) : 0.0;
        }, "player health");
        watch("sb_enemies", [this] { return static_cast<double>(ctx_.scene.registry.count<Brain>()); }, "monsters alive");
        watch("sb_arrows", [this] {
            const Inventory* inv = ctx_.scene.registry.get<Inventory>(ctx_.scene.playerEntity);
            return inv ? static_cast<double>(inv->arrows) : 0.0;
        }, "arrows carried");
        const auto stuckArrow = [this](int axis) { // the newest arrow stuck in the world (most life left)
            float life = -1.0f, at = 0.0f;
            ctx_.scene.registry.each<Projectile, dangine::Transform>([&](Entity, Projectile& p, dangine::Transform& t) {
                if (p.stuck && p.life > life) life = p.life, at = t.position[axis];
            });
            return static_cast<double>(at);
        };
        watch("sb_stuck", [this] {
            int n = 0;
            ctx_.scene.registry.each<Projectile>([&](Entity, Projectile& p) { n += p.stuck ? 1 : 0; });
            return static_cast<double>(n);
        }, "arrows stuck in the world");
        watch("sb_stuck_x", [stuckArrow] { return stuckArrow(0); }, "x of the newest stuck arrow");
        watch("sb_stuck_y", [stuckArrow] { return stuckArrow(1); }, "y of the newest stuck arrow");
        watch("sb_stuck_z", [stuckArrow] { return stuckArrow(2); }, "z of the newest stuck arrow");
        watch("sb_weapons", [this] {
            const Armory* a = ctx_.scene.registry.get<Armory>(ctx_.scene.playerEntity);
            return a ? static_cast<double>(a->owned.size()) : 0.0;
        }, "weapons carried (fists count)");
        watch("cs_active", [] { return dangine::cutsceneActive() ? 1.0 : 0.0; }, "a cutscene is playing");
        watch("cs_step", [] { return static_cast<double>(dangine::cutsceneStep()); }, "the playing cutscene's step (-1: none)");
        watch("sb_awake", [this] { return static_cast<double>(dangine::sleepCounts(ctx_.scene).awake); }, "brains, bodies and animators awake (near the player)");
        watch("sb_asleep", [this] { return static_cast<double>(dangine::sleepCounts(ctx_.scene).asleep); }, "brains, bodies and animators asleep (far away)");
        watch("ar_entities_tracked", [this] { return static_cast<double>(dangine::areaTrackedCount(ctx_.scene)); }, "entities carrying their dungeon area (InArea)");
        watch("ar_player_area", [this] { const dangine::InArea* a = ctx_.scene.registry.get<dangine::InArea>(ctx_.scene.playerEntity); return a ? a->area : -1.0; }, "the dungeon area the player is in (-1: none)");
        watch("sb_doors_open", [this] { return static_cast<double>(doorsOpen(ctx_)); }, "doors open");
        watch("sb_speaking", [this] { return static_cast<double>(ctx_.scene.registry.count<dangine::Speech>()); }, "entities speaking (bubbles)");
        watch("sb_bubbles", [this] { return static_cast<double>(bubbles_); }, "speech bubbles drawn last frame");
        watch("sb_statics_drawn", [this] { return static_cast<double>(staticsDrawn_); }, "level meshes drawn last frame");
        watch("sb_statics_culled", [this] { return static_cast<double>(staticsCulled_); }, "level meshes skipped last frame: outside the view (r_cull)");
        watch("sb_shop", [this] { return ctx_.openShop ? 1.0 : 0.0; }, "1 while talking to a merchant");
        watch("sb_errand", [this] { return ctx_.scene.errand.active ? 1.0 : 0.0; }, "1 while the bot runs an errand");
        watch("sb_quests", [this] { return static_cast<double>(dangine::questsDone(ctx_.scene, quests_)); }, "quests completed");
        watch("sb_bosses", [this] {
            int n = 0;
            for (const char* f : {"cleared:crypt", "cleared:hollow", "cleared:temple", "cleared:barrow", "cleared:spire"}) {
                n += ctx_.scene.flags.contains(f) ? 1 : 0;
            }
            return static_cast<double>(n);
        }, "dungeon masters slain");
        watch("sb_plevel", [this] {
            const Experience* x = ctx_.scene.registry.get<Experience>(ctx_.scene.playerEntity);
            return x ? static_cast<double>(x->level) : 0.0;
        }, "player level (1..5)");
        watch("sb_xp", [this] {
            const Experience* x = ctx_.scene.registry.get<Experience>(ctx_.scene.playerEntity);
            return x ? static_cast<double>(x->xp) : 0.0;
        }, "player experience");
        watch("sb_danger", [this] {
            const dangine::Transform* t = ctx_.scene.registry.get<dangine::Transform>(ctx_.scene.playerEntity);
            return t ? static_cast<double>(dangerAt(ctx_, t->position)) : 0.0;
        }, "danger level where the player stands");
        watch("sb_region", [this] { return static_cast<double>(ctx_.region); }, "biome index (-1 underground)");
        watch("sb_level_max", [this] {
            int m = 0;
            ctx_.scene.registry.each<Level>([&](dangine::Entity, Level& l) { m = std::max(m, l.value); });
            return static_cast<double>(m);
        }, "highest monster level in the level");
        watch("sb_exhibits_missing", [this] {
            return static_cast<double>(prefabNames().size()) - static_cast<double>(ctx_.scene.registry.count<Exhibit>()) - ctx_.galleryLeftOut;
        }, "gallery: prefabs not on show (besides those its skip lists leave out)");
        watch("sb_texture_squares", [this] {
            std::set<dangine::TextureHandle> seen;
            for (const auto& st : ctx_.scene.world.view.statics) seen.insert(st.texture);
            return static_cast<double>(seen.size());
        }, "distinct textures on the level's floor, walls and ceiling");
        watch("ed_paint_ms", [this] { return static_cast<double>(editor_.paintMs()); }, "ms the editor spent drawing its Blend2D views last frame");
        watch("ed_paints", [this] { return static_cast<double>(editor_.paints()); }, "Blend2D views redrawn last frame");
        watch("ed_active", [this] { return editor_.active() ? 1.0 : 0.0; }, "1 while the level editor is on");
        watch("ed_selected", [this] { return static_cast<double>(editor_.selected()); }, "editor: selected entity index (-1 none)");
        watch("ed_entities", [this] { return static_cast<double>(editor_.entityCount()); }, "editor: entities in the level document");
        watch("ed_blocks", [this] { return static_cast<double>(editor_.blockCount()); }, "editor: blockout shapes in the document");
        watch("map_w", [this] { return static_cast<double>(ctx_.scene.world.map.width()); }, "loaded grid: width in tiles");
        watch("map_h", [this] { return static_cast<double>(ctx_.scene.world.map.height()); }, "loaded grid: height in tiles");
        watch("map_origin_c", [this] { return static_cast<double>(ctx_.scene.world.map.origin.x); }, "loaded grid: world column of its first tile");
        watch("map_origin_r", [this] { return static_cast<double>(ctx_.scene.world.map.origin.y); }, "loaded grid: world row of its first tile");
        watch("ed_gizmo_hover", [this] { return static_cast<double>(editor_.gizmoHover()); }, "editor: gizmo handle aimed at (-1 none, 0-2 axes, 3 ring, 4-6 move planes: 5 the floor)");
        watch("ed_gizmo_drag", [this] { return static_cast<double>(editor_.gizmoDragged()); }, "editor: gizmo handle being dragged (-1 none)");
        watch("ed_sel_x", [this] { return static_cast<double>(editor_.selectionPos().x); }, "editor: selected entry's position x");
        watch("ed_sel_y", [this] { return static_cast<double>(editor_.selectionPos().y); }, "editor: selected block's base y");
        watch("ed_sel_z", [this] { return static_cast<double>(editor_.selectionPos().z); }, "editor: selected entry's position z");
        watch("ed_sel_yaw", [this] { return static_cast<double>(editor_.selectionPos().w); }, "editor: selected entry's yaw (degrees)");
        watch("ed_sel_pitch", [this] { const auto* it = editor_.selectedEntry(); return it ? static_cast<double>(it->value("pitch", 0.0f)) : 0.0; }, "editor: selected entity / block pitch (degrees; the full gizmo)");
        watch("ed_sel_roll", [this] { const auto* it = editor_.selectedEntry(); return it ? static_cast<double>(it->value("roll", 0.0f)) : 0.0; }, "editor: selected entity / block roll (degrees; the full gizmo)");
        watch("ed_gizmo_full", [this] { return editor_.gizmoFull() ? 1.0 : 0.0; }, "editor: the full gizmo (its key held: up / down, pitch and roll)");
        watch("ed_paused", [this] { return editor_.active() && editor_.paused() ? 1.0 : 0.0; }, "editor: the studio's 3D view is not focused, so the world is paused (and the engine idles)");
        watch("ed_aim3d", [this] { return editor_.aiming3D() ? 1.0 : 0.0; }, "editor studio: the 3D view holds the mouse");
        watch("ed_looking", [this] { return editor_.looking() ? 1.0 : 0.0; }, "editor: right click held, the mouse looks and WASD fly");
        watch("ed_focus3d", [this] { return editor_.viewFocused() ? 1.0 : 0.0; }, "editor studio: the 3D view has the keys (clicked; Enter: full window)");
        watch("ed_studio", [this] { return editor_.active() && editor_.studio() ? 1.0 : 0.0; }, "editor: the studio (menu bar, four views) is up");
        watch("ed_full_window", [this] { return launcher_ && playing_ && editor_.active() ? 1.0 : 0.0; }, "editor exe: the full-window edit mode (Enter from the studio)");
        watch("ed_playing", [this] { return launcher_ && playing_ && !editor_.active() ? 1.0 : 0.0; }, "editor exe: the game itself is running (F4 / Play)");
        watch("ed_controls", [this] { return editor_.controlsOpen() ? 1.0 : 0.0; }, "editor: the Editor controls window is open");
        watch("ed_key_capture", [this] { return static_cast<double>(editor_.keyCapture()); }, "editor controls: binding waiting for a key (-1 none)");
        watch("ed_right_hold", [] { return dangine::Editor::rightClickHolds() ? 1.0 : 0.0; }, "editor in game: right click is held to look (else it toggles the cursor)");
        watch("ed_flying", [this] { return editor_.flying() ? 1.0 : 0.0; }, "editor in game: out of body (flying)");
        watch("ed_sel_scale", [this] { return static_cast<double>(editor_.selectionScale()); }, "editor: selected entity's scale");
        watch("sb_playing", [this] { return playing_ ? 1.0 : 0.0; }, "editor exe: Play is running");
        watch("in_captured", [] { return dangine::input().mouseCaptured() ? 1.0 : 0.0; }, "the mouse is captured (look)");
        watch("ed_storey", [this] { return static_cast<double>(editor_.storey()); }, "editor: the storey Wall, Floor and the shape tools work on");
        watch("ed_storeys", [this] { return static_cast<double>(editor_.storeyCount()); }, "editor: storeys in the level");
        watch("ed_help", [this] { return editor_.helpOpen() ? 1.0 : 0.0; }, "editor: the F1 help window is open");
        watch("ed_dirty",[this] { return editor_.dirty() ? 1.0 : 0.0; }, "editor: unsaved edits");
        watch("sb_outdoors", [this] { return ctx_.scene.world.terrain ? 1.0 : 0.0; }, "1 in the overworld, 0 underground");
        watch("ed_ground", [this] {
            const glm::vec3 p = ctx_.scene.player->body().position;
            return ctx_.scene.world.terrain ? static_cast<double>(ctx_.scene.world.terrain->heightAt(p.x, p.z)) : 0.0;
        }, "terrain height under the player (m; 0 underground)");
        registerCommands();
        registerGameDataCommands();
        dangine::registerAreaCull(cull_);
        watch("sb_weapons", [this] { const Armory* a = ctx_.scene.registry.get<Armory>(ctx_.scene.playerEntity); return a ? static_cast<double>(a->owned.size()) : 0.0; }, "weapons carried, fists included (at most 1 + Armory::kSlots)");
        watch("sb_blow_pending", [this] { const Armory* a = ctx_.scene.registry.get<Armory>(ctx_.scene.playerEntity); return a && a->hitAt >= 0.0f ? 1.0 : 0.0; }, "1 while an attack clip is before its hit / release moment");
        watch("sb_charge", [this] { return static_cast<double>(playerCharge(ctx_)); }, "the attack being charged, 0..1 (-1 not charging)");
        // The last level load (dangine::LoadStats): total, phases, what it built.
        watch("ld_ms_total", [this] { return ctx_.scene.loadStats.totalMs; }, "last level load: milliseconds in all");
        for (const char* phase : kLoadPhases) {
            watch(std::string("ld_ms_") + phase, [this, phase] { return ctx_.scene.loadStats.ms(phase); },
                  std::string("last level load: milliseconds in phase ") + phase);
        }
        watch("ld_ms_assets", [this] { return ctx_.scene.loadStats.assetMs; }, "last level load: milliseconds reading models/textures from disk (inside the phases)");
        watch("ld_asset_loads", [this] { return static_cast<double>(ctx_.scene.loadStats.assetLoads); }, "last level load: models/textures read from disk");
        watch("ld_entities", [this] { return static_cast<double>(ctx_.scene.loadStats.entities); }, "last level load: entities");
        watch("ld_colliders", [this] { return static_cast<double>(ctx_.scene.loadStats.colliders); }, "last level load: collision boxes");
        watch("ld_statics", [this] { return static_cast<double>(ctx_.scene.loadStats.statics); }, "last level load: level meshes (statics)");
        watch("sb_shells", [this] { const int* n = ammoCount(ctx_, "shells"); return n ? static_cast<double>(*n) : 0.0; }, "shotgun shells carried");
        watch("sb_spikes", [this] { const int* n = ammoCount(ctx_, "spikes"); return n ? static_cast<double>(*n) : 0.0; }, "spikes carried (the spike gun)");
        watch("sb_rockets", [this] { const int* n = ammoCount(ctx_, "rockets"); return n ? static_cast<double>(*n) : 0.0; }, "rockets / grenades carried");
        watch("sb_weapon_damage", [this] { return static_cast<double>(equippedWeapon(ctx_).damage); }, "equipped weapon: damage per hit (weapons.csv)");
        dangine::registerEditorTools(editor_); // ed_tools, ed_tool_<id>, ed_action_<id>
        registerRigCommands(ctx_);
        dangine::registerChunkEntityCommands(ctx_.scene); // chunk_load / chunk_unload / chunk_reload, ce_* watches
        editor_.setThumbnails(&thumbs_);
        // The loot popup's icons: the item's prefab thumbnail, built the first time it is shown.
        hud_.setIconSource([this](const std::string& item) { return thumbs_.ensure(ctx_.scene, *ctx_.scene.renderer, itemPrefab(item)); });
        watch("hud_loot", [this] { return static_cast<double>(hud_.lootShown()); }, "entries on the loot popup (a chest's haul, right side)");
        watch("sb_chests_open", [this] {
            int n = 0;
            ctx_.scene.registry.each<Chest>([&](dangine::Entity, Chest& c) { n += c.opened ? 1 : 0; });
            return static_cast<double>(n);
        }, "chests in the level that are open");
        // Player settings, and the title menu (not for test runs: they drive the game directly).
        scripted_ = cvars().find("script_active") && cvars().find("script_active")->asBool();
        dangine::registerEditorSettings();
        registerSandboxEditorSettings(); // look speed, field of view; god mode and frozen monsters while editing
        cvars().set("dev_overlay", "0"); // off at start: F1 in play, or the editor's Editor controls (kept in editor_settings.json)
        if (!scripted_) dangine::loadSettings(kSettingsFile);
        if (!launcher_ && !scripted_) dangine::loadEditorSettings(true); // edit mode's own settings (god mode, frozen world...)
        if (launcher_) { // the editor: a maximized window (not the game's fullscreen), its own settings, bigger text
            gameFullscreen_ = dangine::cvars().find("r_fullscreen")->value;
            dangine::cvars().set("r_fullscreen", "0");
            if (!scripted_) dangine::loadEditorSettings(false);
            ImGuiIO& io = ImGui::GetIO();
            io.FontDefault = io.Fonts->AddFontDefaultVector(); // scalable, so ed_font_size stays sharp
        }
        if (launcher_ && levelOk_) { // straight into the editor studio, cursor free
            started_ = true;
            editor_.setStudio(true);
            std::string why;
            if (!editor_.begin(why)) log::warn("editor: {}", why);
        } else if (!scripted_) {
            menu_.open(dangine::Menu::Screen::Main, false);
        }
        watch("sb_menu", [this] { return static_cast<double>(menu_.screen()); }, "0 closed, 1 main menu, 2 settings, 3 debug");
        menu_.setDebugItems(debugItems());
        menu_.setTitle("SANDBOX", "- a dungeon crawler in Greyhollow Vale -"); // the game's name, not the engine's
        menu_.setItems({"New game", "The gallery"});
        return true;
    }

    bool onEscape() override {
        if (!levelOk_) return false;
        if (menu_.isOpen()) {
            leaveSettings();
            apply(menu_.back());
        } else if (editor_.capturingKey()) { // Editor controls: Esc cancels binding a key
            editor_.cancelKeyCapture();
        } else if (editor_.active() && dangine::input().mouseCaptured()) {
            dangine::input().setMouseCaptured(false); // the cursor, for the editor panel
        } else { // the game's main menu, also in the editor exe's game (back to the studio: F4, then Enter)
            menu_.open(dangine::Menu::Screen::Main, started_);
            dangine::input().setMouseCaptured(false);
        }
        return true;
    }
    bool wantsMouseCapture() const override { return !menu_.isOpen() && !editor_.active(); } // the editor captures itself
    void onImGui() override {
        if (menu_.isOpen()) return;
        editor_.imgui();
        dangine::dataTablesWindow(); // data_tables_window.h: open from the editor or `ed_tables open`
    }
    dangine::ScreenRect sceneArea() const override { return menu_.isOpen() ? dangine::ScreenRect{} : editor_.sceneArea(); }
    bool showsFrame() const override { return !menu_.isOpen() && editor_.showsFrame(); } // the studio's 3D window
    // The developer overlay: F1 in play (or Debug overlay on the F3 screen); while editing, the editor's
    // Editor controls (F1 is the editor's help there).
    // The debug overlay (F1 in the studio): how the last level load spent its time.
    void onDebugOverlay() override {
        dangine::chunkOverlay(chunks_);
        dangine::areaStreamOverlay(ctx_.scene); // dungeon areas: total, loaded, loading, visible
        const dangine::LoadStats& ls = ctx_.scene.loadStats;
        if (ls.level.empty() || !ImGui::CollapsingHeader("Level load", ImGuiTreeNodeFlags_DefaultOpen)) return;
        ImGui::Text("%s: %.1f ms   (disk %.1f ms, %d files)", ls.level.c_str(), ls.totalMs, ls.assetMs, ls.assetLoads);
        if (ImGui::BeginTable("##phases", 2, ImGuiTableFlags_SizingFixedFit)) {
            for (const auto& [name, ms] : ls.phases) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(name.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%7.2f ms", ms);
            }
            ImGui::EndTable();
        }
        ImGui::Text("%d entities  %d colliders  %d statics", ls.entities, ls.colliders, ls.statics);
        const dangine::AssetCache& a = ctx_.scene.assets;
        ImGui::Text("cached: %zu models  %zu textures  %zu rigs", a.models.size(), a.textures.size(), a.rigs.size());
        ImGui::Text("now: %zu entities", ctx_.scene.registry.entities().size());
    }

    bool devOverlayAllowed() const override { return !menu_.isOpen(); }
    // The paused studio redraws only on input (or ten times a second): its panels stay live, the GPU rests.
    float idleWaitSeconds() const override {
        return editor_.active() && editor_.paused() && thumbs_.ready() && !scripted_ ? 0.1f : 0.0f;
    }
    bool devOverlayKey() const override { return !editor_.active(); } // in play F1 toggles it; while editing F1 is the help
    bool perfCounts() const override { return levelOk_ && !menu_.isOpen(); } // play, not menus
    std::string perfContext() const override {
        const glm::vec3 p = player_.body().position;
        return std::format("level={} region={} pos=({:.1f},{:.1f},{:.1f}) yaw={:.0f} entities={} weapon={}", ctx_.scene.world.name,
                           ctx_.region, p.x, p.y, p.z, glm::degrees(player_.camera().yaw), ctx_.scene.registry.entities().size(),
                           equippedWeapon(ctx_).id);
    }

    void onUpdate(float dt) override {
        pollGameData(); // hot reload of assets/data/*.csv
        if (!levelOk_) return;
        // Overworld chunks around the camera being drawn (before anything moves on their ground).
        chunks_.update((dangine::cutsceneActive() && !editor_.active() ? dangine::cutsceneCamera() : player_.camera()).position, dt, dangine::chunkLoadDistance());
        dangine::areaStreamUpdate(ctx_.scene, player_.body().position, cull_.seen()); // dungeon areas load and unload around the player; what is in sight stays
        dangine::Input& in = dangine::input();
        if (launcher_ && !launched_) { // +ed_level arrives after onInit: open that level now
            launched_ = true;
            if (edLevel_->value != ctx_.scene.world.name && enter(edLevel_->value, "start")) {
                std::string why;
                editor_.end();
                if (!editor_.begin(why)) hud_.message("Cannot edit: " + why + ".");
            }
        }
        if (in.pressed(dangine::Key::F3)) { // straight to the debug screen (and back)
            if (menu_.screen() == dangine::Menu::Screen::Debug) apply(menu_.back()), apply(menu_.back());
            else menu_.open(dangine::Menu::Screen::Debug, started_), dangine::input().setMouseCaptured(false);
        }
        player_.setFov(fov_->asFloat());
        player_.setInvertY(invertY_->asBool());
        if (menu_.isOpen()) { // paused: only the menu runs (and the title backdrop drifts)
            const dangine::Menu::Screen before = menu_.screen();
            apply(menu_.update(in));
            if (before == dangine::Menu::Screen::Settings) settingsTouched_ = true;
            if (menu_.screen() != dangine::Menu::Screen::Settings) leaveSettings();
            if (!started_) player_.idleTurn(dt * 0.05f);
            time_ += dt;
            return;
        }
        // Enter (editor exe), with the studio's 3D view focused (clicked): its view goes full window, on
        // foot, in edit mode (F4 there: the game itself); Enter again, from either, back to the studio.
        const bool enterKey = launcher_ && in.pressed(dangine::Key::Return) && !ImGui::GetIO().WantTextInput;
        const bool menuItem = launcher_ && editor_.takeFullWindow(); // Play > Edit in the full window
        if (enterKey || menuItem) {
            if (editor_.active() && !playing_ && (menuItem || editor_.viewFocused())) {
                startPlay();
                toggleEdit(); // the in-game edit mode: walks (the fly key flies)
                if (editor_.active() && !dangine::Editor::rightClickHolds()) dangine::input().setMouseCaptured(true); // toggle: the crosshair
                hud_.message("Edit mode, full window. F4: play, Enter: back to the studio.");
            } else if (playing_ && editor_.active()) { // from the full-window edit mode only (the game: F4 first)
                backToEditor();
            }
        }
        if (dangine::hit(in, dangine::Act::Edit) || editor_.takePlay()) {
            if (launcher_ && editor_.active() && !playing_) startPlay(); // the studio's Play
            else toggleEdit(); // in game, and in the studio's Play: the in-game edit mode
        }
        if (const std::string level = editor_.takeOpenLevel(); !level.empty() && enter(level, "start")) {
            std::string why;
            if (!editor_.begin(why)) hud_.message("Cannot edit: " + why + ".");
        }
        if (editor_.active()) { // the game holds still; the camera flies
            player_.setMoveKeys(editor_.cameraKeys() && !dangine::held(in, dangine::Act::Nudge)); // nudging moves the selection, not the camera
            // A gizmo handle held at the crosshair (or grabbed this frame): the mouse drags it instead.
            player_.setMouseLook(!editor_.holdsCamera() && !(editor_.aimsAtHandle() && in.pressed(dangine::Key::MouseLeft)));
            player_.update(dt, in, mouseSensitivity_->asFloat());
            player_.setMoveKeys(true);
            player_.setMouseLook(true);
            editor_.update(in, dt);
            if (editor_.paused()) return; // the studio's 3D view is not focused: nothing runs
            if (editor_.animate()) time_ += dt, animatorSystem(ctx_.scene, dt);
            if (!editor_.freezesWorld()) { // Settings > Edit mode: the level runs around you
                dangine::playerSyncSystem(ctx_.scene);
                dangine::areaTrackSystem(ctx_.scene);
                dangine::sleepSystem(ctx_.scene, 60.0f);
                brainSystem(ctx_, dt);
                dangine::bodySystem(ctx_.scene, dt);
                projectileSystem(ctx_, dt);
                combatSystem(ctx_, dt);
            }
            return;
        }
        if (dangine::cutsceneActive()) { // the scene has the camera; Space / E / Enter skips it
            const bool skip = in.pressed(dangine::Key::Space) || in.pressed(dangine::Key::E) || in.pressed(dangine::Key::Return);
            time_ += dt;
            dangine::cutsceneSystem(ctx_.scene, dt, skip);
            animatorSystem(ctx_.scene, dt);
            dangine::dialogueSystem(ctx_.scene, dt);
            return;
        }
        if (dangine::hit(in, dangine::Act::Noclip)) player_.setNoclip(!player_.noclip());
        player_.update(dt, in, mouseSensitivity_->asFloat());
        handleActions(in);
        time_ += dt;
        dangine::playerSyncSystem(ctx_.scene);
        dangine::chunkEdgeSystem(ctx_.scene);
        dangine::areaTrackSystem(ctx_.scene);
        dangine::sleepSystem(ctx_.scene, 60.0f);
        brainSystem(ctx_, dt);
        dangine::bodySystem(ctx_.scene, dt);
        dangine::errandSystem(ctx_.scene, dt);
        armorySystem(ctx_, dt);
        projectileSystem(ctx_, dt);
        combatSystem(ctx_, dt);
        animatorSystem(ctx_.scene, dt);
        pickupSystem(ctx_);
        townSystem(ctx_);
        doorSystem(ctx_, dt);
        dangine::conversationSystem(ctx_.scene, dt);
        dangine::dialogueSystem(ctx_.scene, dt);
        gallerySystem(ctx_);
        gateSystem(ctx_, dt);
        updateLoadout();
        dangine::portalSystem(ctx_.scene, dt);
        regionSystem(ctx_, dt);
        hud_.observe(player_, time_);
        if (ctx_.scene.travel) {
            const dangine::Travel travel = *ctx_.scene.travel;
            ctx_.scene.travel.reset();
            if (!travel.message.empty()) hud_.message(travel.message);
            enter(travel.level, travel.spawn);
        }
    }

    void onRender(dangine::FrameContext& frame) override {
        dangine::Renderer& r = frame.renderer;
        if (testPattern_->asBool() || !levelOk_) {
            r.clear({0.0f, 0.0f, 0.0f, 1.0f});
            r.drawTestPattern(static_cast<float>(frame.time));
            return;
        }
        const dangine::LevelView& view = ctx_.scene.world.view;
        r.clear({view.clearColor, 1.0f});
        r.setLightLevels(std::max(lightBands_->asInt(), 0));
        r.setBrightness(brightness_->asFloat());
        r.setEffectsTime(static_cast<float>(time_)); // the haze's flame flicker pauses with the game clock
        const bool scene = dangine::cutsceneActive() && !editor_.active();
        const dangine::Camera& cam = scene ? dangine::cutsceneCamera() : player_.camera();
        drawWorld(r, cam); // in the editor too: its 3D view is this frame
        dangine::drawAreaView(ctx_.scene, r, editor_.active()); // View > Areas (editor) or r_show_areas
        dangine::drawChunkView(ctx_.scene, r, chunks_);          // r_show_chunks: the overworld's chunks
        if (editor_.active()) thumbs_.update(ctx_.scene, r); // the Place palette (a few per frame, then nothing)
        if (!menu_.isOpen() && !editor_.active() && !scene) drawViewModel(ctx_, r, time_);
        if (!menu_.isOpen() && !editor_.active()) bubbles_ = dangine::drawDialogue(ctx_.scene, r, cam);
        if (menu_.isOpen()) {
            menu_.draw(r, time_);
        } else if (scene) {
            dangine::drawCutscene(r);
        } else if (editor_.active()) {
            editor_.draw(r);
        } else if (showHud_->asBool()) {
            const Health* h = ctx_.scene.registry.get<Health>(ctx_.scene.playerEntity);
            hud_.setShowFps(showFps_->asBool());
            hud_.draw(r, player_, time_, h ? h->hp : 0.0f, h && h->hurtFlash > 0.0f);
            dangine::drawConversation(ctx_.scene, r);
        }
        if (!thumbsSheet_.empty()) { // thumbs_test: after the scene, so the frame's state must survive it
            const auto t0 = std::chrono::steady_clock::now();
            thumbs_.reset(r); // from scratch every time: the timing covers them all
            thumbs_.update(ctx_.scene, r, 1e9f);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            const bool ok = thumbs_.saveContactSheet(r, thumbsSheet_);
            dangine::log::info("thumbs_test: {} prefabs in {:.1f} ms; contact sheet {} {}", prefabNames().size(), ms,
                               thumbsSheet_, ok ? "written" : "FAILED");
            thumbsSheet_.clear();
        }
    }

private:
    static constexpr const char* kSettingsFile = "settings.json";

    void drawWorld(dangine::Renderer& r, const dangine::Camera& camera) {
        const dangine::LevelView& view = ctx_.scene.world.view;
        r.setCamera(camera);
        if (view.sky) {
            dangine::SkySettings sky = *view.sky;
            sky.time = static_cast<float>(time_);
            r.drawSky(sky);
        }
        dangine::FogSettings fog = view.fog;
        if (!haze_->asBool()) fog.density = fog.scatter = 0.0f;
        r.setFog(fog);
        // Level meshes outside the view are skipped (the renderer draws whatever it is given).
        const float aspect = static_cast<float>(r.targetWidth()) / static_cast<float>(std::max(r.targetHeight(), 1));
        const dangine::Frustum frustum = dangine::cameraFrustum(camera, aspect);
        const bool cull = cullStatics_->asBool();
        staticsDrawn_ = staticsCulled_ = 0;
        cull_ = dangine::cullForCamera(ctx_.scene, camera, aspect, !editor_.active()); // dungeon areas out of sight (area_cull.h)
        for (const dangine::LevelView::Static& s : view.statics) {
            if (!cull_.shows(s.area)) {
                ++cull_.staticsHidden;
                continue;
            }
            if (cull && s.bounds && !frustum.intersects(*s.bounds)) {
                ++staticsCulled_;
                continue;
            }
            ++staticsDrawn_;
            const bool sel = s.blockIndex >= 0 && s.blockIndex == ctx_.scene.selectedBlock, hov = s.blockIndex >= 0 && s.blockIndex == ctx_.scene.highlightBlock;
            if (sel || hov) r.drawMesh(s.mesh, s.texture, glm::mat4(1.0f), glm::vec4(dangine::markTint(glm::vec3(1.0f), sel, hov, time_), 1.0f));
            else r.drawMesh(s.mesh, s.texture, glm::mat4(1.0f));
        }
        dangine::renderSystem(ctx_.scene, r, time_, &cull_);
    }

    static std::string onOff(bool on) { return on ? "ON" : "OFF"; }
    static void toggle(const char* cvar) {
        dangine::CVar* v = dangine::cvars().find(cvar);
        if (v) dangine::cvars().set(cvar, v->asBool() ? "0" : "1");
    }
    static std::function<std::string()> cvarState(const char* cvar) {
        return [cvar] { const dangine::CVar* v = dangine::cvars().find(cvar); return onOff(v && v->asBool()); };
    }
    static std::function<void()> run(const char* command) {
        return [command] { dangine::log::info("debug: {}", dangine::console().exec(command)); };
    }
    std::vector<dangine::Menu::DebugItem> debugItems() {
        return {
            {"Wireframe", cvarState("r_wireframe"), [] { toggle("r_wireframe"); }},
            {"God mode", cvarState("sb_god"), [] { toggle("sb_god"); }},
            {"No clip", [this] { return onOff(player_.noclip()); }, [this] { player_.setNoclip(!player_.noclip()); }},
            {"Infinite ammo", cvarState("sb_infinite_ammo"), [] { toggle("sb_infinite_ammo"); }},
            {"Freeze monsters", cvarState("sb_freeze_ai"), [] { toggle("sb_freeze_ai"); }},
            {"Debug overlay", cvarState("dev_overlay"), [] { toggle("dev_overlay"); }},
            {"Chunk outlines", cvarState("r_show_chunks"), [] { toggle("r_show_chunks"); }},
            {"Area outlines", cvarState("r_show_areas"), [] { toggle("r_show_areas"); }},
            {"All weapons and ammo", nullptr, run("giveall")},
            {"Full health", nullptr, run("heal")},
            {"Max level", nullptr, run("maxlevel")},
            {"Kill all monsters", nullptr, run("killall")},
        };
    }

    void leaveSettings() {
        if (settingsTouched_ && !scripted_) { // the editor never changes the game's fullscreen choice
            std::string fullscreen;
            if (launcher_) fullscreen = dangine::cvars().find("r_fullscreen")->value, dangine::cvars().set("r_fullscreen", gameFullscreen_);
            dangine::saveSettings(kSettingsFile);
            if (launcher_) dangine::cvars().set("r_fullscreen", fullscreen);
        }
        settingsTouched_ = false;
    }

    void closeMenu() {
        menu_.close();
        started_ = true;
        dangine::input().setMouseCaptured(true);
    }

    void apply(dangine::Menu::Action action) {
        switch (action) {
        case dangine::Menu::Action::None: break;
        case dangine::Menu::Action::Resume: closeMenu(); break;
        case dangine::Menu::Action::Choose:
            if (menu_.chosen() == "The gallery") {
                dangine::console().exec("level gallery");
                closeMenu();
                break;
            }
            dangine::console().exec("level overworld"); // New game
            dangine::console().exec("respawn");
            closeMenu();
            if (intro_->asBool() && !scripted_) {
                std::string why;
                if (!dangine::playCutscene(ctx_.scene, "intro", player_.camera(), why)) dangine::log::warn("intro: {}", why);
            }
            break;
        case dangine::Menu::Action::Quit:
            leaveSettings();
            dangine::console().exec("quit");
            break;
        }
    }

    // Keys and mouse -> game actions. With a shop open, number keys buy instead of switching weapons.
    void handleActions(dangine::Input& in) {
        using dangine::Key;
        // Held: attacks at the weapon's rhythm. The second attack is the weapon's other move.
        playerAttackInput(ctx_, held(in, Play::Attack), held(in, Play::AttackAlt)); // guns fire while held; charging weapons strike on release
        if (hit(in, Play::Use)) interact(ctx_);
        if (hit(in, Play::Potion)) drinkPotion(ctx_);
        const Key digits[] = {Key::Num1, Key::Num2, Key::Num3, Key::Num4, Key::Num5, Key::Num6, Key::Num7, Key::Num8, Key::Num9};
        const bool choosing = dangine::conversationChoices(ctx_.scene) > 0; // number keys and the wheel answer
        for (int i = 0; i < 9; ++i) {
            if (!in.pressed(digits[i])) continue;
            if (choosing) dangine::pickChoice(ctx_.scene, i);
            else if (ctx_.openShop) buy(ctx_, i);
            else selectWeapon(ctx_, i);
        }
        if (const float wheel = in.mouseWheel(); wheel != 0.0f) {
            if (choosing) dangine::moveChoice(ctx_.scene, wheel > 0.0f ? -1 : 1);
            else cycleWeapon(ctx_, wheel > 0.0f ? -1 : 1);
        }
    }

    void updateLoadout() {
        const Inventory* inv = ctx_.scene.registry.get<Inventory>(ctx_.scene.playerEntity);
        const WeaponDef& w = equippedWeapon(ctx_);
        std::string items;
        if (inv) {
            const std::string ammo = w.ammoName();
            if (inv->arrows > 0 || ammo == "arrows") items += std::format("ARROWS {}  ", inv->arrows);
            if (inv->shells > 0 || ammo == "shells") items += std::format("SHELLS {}  ", inv->shells);
            if (inv->spikes > 0 || ammo == "spikes") items += std::format("SPIKES {}  ", inv->spikes);
            if (inv->rockets > 0 || ammo == "rockets") items += std::format("ROCKETS {}  ", inv->rockets);
            if (inv->potions > 0) items += std::format("POTIONS {}  ", inv->potions);
            items += std::format("GEMS {}", inv->gems);
        }
        std::string name(w.name);
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        hud_.setLoadout(name, items);
        hud_.setCharge(playerCharge(ctx_));
        if (const Experience* x = ctx_.scene.registry.get<Experience>(ctx_.scene.playerEntity)) hud_.setLevel(x->level, levelProgress(*x));
    }

    // The editor exe's Play: the game runs from the camera; F4 or Esc comes back to the level as it
    // was being edited (the camera where it was, the level rebuilt from the document: whatever play
    // changed, picked up or killed is undone), also after play went through a door to another level.
    void startPlay() {
        playLevel_ = ctx_.scene.world.name;
        playFeet_ = player_.body().position; // the editor's camera, back there afterwards
        playYaw_ = glm::degrees(player_.camera().yaw);
        playPitch_ = glm::degrees(player_.camera().pitch);
        const std::optional<dangine::SpawnPoint> start = editor_.playerStart();
        editor_.end();
        if (start) { // the player starts at the level's player start, whatever the camera was doing
            player_.teleport(start->position);
            player_.lookAngles(start->yawDeg, 0.0f);
        }
        playing_ = true;
        started_ = true; // Esc's main menu offers Continue
        hud_.message("Playing. F4: edit mode (Enter there: back to the studio), Esc: menu.");
    }
    void backToEditor() {
        playing_ = false;
        editor_.end(); // the in-game edit mode, if on (its edits stay in the document)
        editor_.setStudio(true);
        if (ctx_.scene.world.name != playLevel_ && !enter(playLevel_, "start")) return;
        std::string why;
        if (!editor_.begin(why)) {
            hud_.message("Cannot edit: " + why + ".");
            return;
        }
        player_.teleport(playFeet_);
        player_.lookAngles(playYaw_, playPitch_);
        editor_.restore();
        dangine::input().setMouseCaptured(false);
    }

    void toggleEdit() {
        if (editor_.active()) {
            editor_.end();
            hud_.message("Edit mode off.");
            return;
        }
        if (launcher_ && playing_) { // the studio's Play: the small in-game edit mode, same document
            if (ctx_.scene.world.name != playLevel_ && editor_.dirty()) { // a fresh document would replace the studio's edits
                hud_.message("Unsaved edits in " + playLevel_ + ": save them in the studio to edit this level.");
                return;
            }
            editor_.setStudio(false);
        }
        editor_.setFromStudio(launcher_ && playing_);
        std::string why;
        if (!editor_.begin(why)) hud_.message("Cannot edit: " + why + ".");
    }

    bool enter(const std::string& level, const std::string& spawn) {
        if (!dangine::loadLevel(ctx_.scene, level, spawn)) return false;
        hud_.setTitle(ctx_.scene.world.title);
        hud_.fadeIn(0.8);
        hud_.message(std::format("{}.", ctx_.scene.world.title));
        return true;
    }

    void registerCommands() {
        using namespace dangine;
        Console& c = console();
        c.addCommand("thumbs_test", "thumbs_test [path=thumbs.png]: build every prefab thumbnail and write a contact sheet",
                     [this](const Console::Args& a, std::string& out) {
                         thumbsSheet_ = a.size() > 1 ? a[1] : "thumbs.png";
                         out += "queued for the next frame (see the log)\n";
                     });
        c.addCommand("respawn", "restart the current level: player to its start, items and monsters back",
                     [this](const Console::Args&, std::string& out) {
                         ctx_.scene.registry.remove<Health>(ctx_.scene.playerEntity); // a fresh start, not a level change:
                         ctx_.scene.registry.remove<Inventory>(ctx_.scene.playerEntity); // nothing carries over
                         ctx_.scene.registry.remove<Armory>(ctx_.scene.playerEntity);
                         ctx_.scene.registry.remove<Experience>(ctx_.scene.playerEntity);
                         ctx_.scene.flags.clear(); // quests, cleared dungeons: the world forgets
                         enter(ctx_.scene.world.name, "start");
                         out += "ok\n";
                     });
        c.addCommand("level", "level [name] [spawn]: show or change the level (overworld, test_room)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += std::format("{} ({})\n", ctx_.scene.world.name, ctx_.scene.world.title);
                             return;
                         }
                         if (menu_.isOpen()) menu_.close(), started_ = true; // tests and MCP drive the game directly
                         out += enter(a[1], a.size() > 2 ? a[2] : "start") ? "ok\n" : "failed (see log)\n";
                     });
        c.addCommand("cutscene", "cutscene <name> | stop: play assets/cutscenes/<name>.json, or end the one playing",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += dangine::cutsceneActive() ? std::format("{} (step {})\n", dangine::cutsceneName(), dangine::cutsceneStep()) : "none\n";
                             return;
                         }
                         if (a[1] == "stop") {
                             dangine::stopCutscene(ctx_.scene);
                             out += "ok\n";
                             return;
                         }
                         if (menu_.isOpen()) menu_.close(), started_ = true;
                         std::string why;
                         out += dangine::playCutscene(ctx_.scene, a[1], player_.camera(), why) ? "ok\n" : why + "\n";
                     });
        c.addCommand("spawn", "spawn <prefab> [distance=2]: create a prefab in front of the player",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += "usage: spawn <prefab> [distance]\n";
                             return;
                         }
                         const float dist = a.size() > 2 ? std::stof(a[2]) : 2.0f;
                         const glm::vec3 f = player_.camera().forward();
                         glm::vec3 at = player_.body().position + glm::normalize(glm::vec3(f.x, 0.0f, f.z)) * dist;
                         if (ctx_.scene.world.terrain) at.y = ctx_.scene.world.terrain->heightAt(at.x, at.z);
                         const Entity e = spawnPrefab(ctx_, a[1], at);
                         if (e == kNoEntity) {
                             out += "unknown prefab; try:";
                             for (auto n : prefabNames()) out += std::format(" {}", n);
                             out += "\n";
                             return;
                         }
                         levelMonsters(ctx_);
                         if (ctx_.scene.registry.has<dangine::SpriteVisual>(e)) {
                             ctx_.scene.registry.add<dangine::LitTint>(e, {sampleGridLight(ctx_.scene.world.map, ctx_.scene.world.lighting, at + glm::vec3(0, 0.5f, 0))});
                         }
                         out += std::format("spawned {} #{} at ({:.1f}, {:.1f})\n", a[1], e, at.x, at.z);
                     });
        c.addCommand("give", "give <item> [count]: gem, arrows, potion, shells, spikes, rockets or weapon:<id> (dagger sword axe bow hammer shotgun rocket_launcher...)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 2) {
                             out += "usage: give <item> [count]\n";
                             return;
                         }
                         const int n = a.size() > 2 ? std::stoi(a[2]) : 1;
                         out += giveItem(ctx_, a[1], n) ? std::format("gave {}\n", itemLabel(a[1], n)) : "cannot give that\n";
                     });
        c.addCommand("weapon", "weapon <slot|id>: ready a carried weapon (slot 1 = fists)",
                     [this](const Console::Args& a, std::string& out) {
                         const Armory* arm = ctx_.scene.registry.get<Armory>(ctx_.scene.playerEntity);
                         if (a.size() < 2 || !arm) {
                             out += std::format("equipped: {}\n", equippedWeapon(ctx_).id);
                             return;
                         }
                         int slot = -1;
                         for (std::size_t i = 0; i < arm->owned.size(); ++i) {
                             if (arm->owned[i] == a[1]) slot = static_cast<int>(i);
                         }
                         if (slot < 0 && std::isdigit(static_cast<unsigned char>(a[1][0]))) slot = std::stoi(a[1]) - 1;
                         out += selectWeapon(ctx_, slot) ? std::format("equipped: {}\n", equippedWeapon(ctx_).id)
                                                         : "not carried\n";
                     });
        c.addCommand("use", "use the thing in front of the player (E): well, merchant", [this](const Console::Args&, std::string& out) {
            out += interact(ctx_) + "\n";
        });
        c.addCommand("buy", "buy <n>: buy offer n (1-based) from the open shop", [this](const Console::Args& a, std::string& out) {
            out += a.size() > 1 && buy(ctx_, std::stoi(a[1]) - 1) ? "bought\n" : "not bought\n";
        });
        c.addCommand("xp", "xp <n>: grant experience (levels up at 100, 260, 480, 760)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() > 1) giveXp(ctx_, std::stoi(a[1]), "granted");
                         const Experience* x = ctx_.scene.registry.get<Experience>(ctx_.scene.playerEntity);
                         out += x ? std::format("level {} xp {}", x->level, x->xp) : std::string("no player");
                         out += "\n";
                     });
        c.addCommand("errand", "errand hunt <boss|nearest|kind> | visit <npc> | enter <level> | stop: let the bot do it",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() == 2 && a[1] == "stop") {
                             dangine::stopErrand(ctx_.scene, "stopped");
                             out += "stopped\n";
                             return;
                         }
                         if (a.size() < 3) {
                             out += std::format("{} {} {}: {}\n", ctx_.scene.errand.active ? "active" : "idle", ctx_.scene.errand.kind,
                                                ctx_.scene.errand.what, ctx_.scene.errand.result);
                             return;
                         }
                         std::string error;
                         out += dangine::startErrand(ctx_.scene, a[1], a[2], error) ? "started\n" : error + "\n";
                     });
        c.addCommand("area_stream", "area_stream load|unload [area]: run the area streaming hooks (area_entities.h) on an area, the player's by default",
                     [this](const Console::Args& a, std::string& out) {
                         const dangine::InArea* here = ctx_.scene.registry.get<dangine::InArea>(ctx_.scene.playerEntity);
                         const int area = a.size() > 2 ? std::stoi(a[2]) : here ? here->area : -1;
                         if (a.size() < 2 || area < 0 || area >= static_cast<int>(ctx_.scene.world.areas.areas.size())) {
                             out += std::format("{} areas; player in area {}\n", ctx_.scene.world.areas.areas.size(), here ? here->area : -1);
                             return;
                         }
                         if (a[1] == "unload") dangine::onAreaUnloaded(ctx_.scene, area);
                         else {
                             const nlohmann::json doc = nlohmann::json::parse(ctx_.scene.world.source, nullptr, false);
                             dangine::onAreaLoaded(ctx_.scene, area, doc.is_object() ? doc.value("entities", nlohmann::json::array()) : nlohmann::json::array());
                         }
                         out += std::format("area {}: {}\n", area, a[1]);
                     });
        c.addCommand("flag", "flag [name]: list world flags, or set one (e.g. cleared:crypt)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() > 1) ctx_.scene.flags.insert(a[1]);
                         for (const std::string& f : ctx_.scene.flags) out += f + "\n";
                     });
        c.addCommand("edit",
                     "edit [on|off|tool <name>|select <i>|nudge <dx> <dz>|rotate <deg>|delete|dup|place <prefab> <x> <z> [yaw]|"
                     "paint wall|floor <col> <row>|sculpt <x> <z> <h>|block <x> <y> <z> [yaw]|selblock <i>|raise <dy>|grow <n> [n|s|e|w]|storey [n|add [height]]|bounds|undo|redo|save [name]|aim]: "
                     "the level editor",
                     [this](const Console::Args& a, std::string& out) {
                         const std::string what = a.size() > 1 ? a[1] : "on";
                         const auto f = [&](std::size_t i) { return a.size() > i ? std::stof(a[i]) : 0.0f; };
                         std::string why;
                         if (what == "on") {
                             if (!editor_.active() && !editor_.begin(why)) out += "cannot edit: " + why + "\n";
                         } else if (what == "off") {
                             if (editor_.active()) editor_.end();
                         } else if (!editor_.active()) {
                             out += "not editing (edit on)\n";
                             return;
                         } else if (what == "tool" && a.size() > 2) {
                             if (!editor_.setTool(a[2], &why)) out += why + "\n";
                         } else if (what == "select") editor_.select(static_cast<int>(f(2)));
                         else if (what == "selblock") editor_.selectBlock(static_cast<int>(f(2)));
                         else if (what == "block" && a.size() > 4) editor_.placeBlock({f(2), f(3), f(4)}, f(5));
                         else if (what == "raise") editor_.raise(f(2));
                         else if (what == "nudge") editor_.nudge({f(2), f(3)});
                         else if (what == "rotate") editor_.rotate(f(2));
                         else if (what == "delete") editor_.remove();
                         else if (what == "dup") editor_.duplicate();
                         else if (what == "place" && a.size() > 4) editor_.place(a[2], {f(3), f(4)}, f(5));
                         else if (what == "paint" && a.size() > 4) editor_.paint({static_cast<int>(f(3)), static_cast<int>(f(4))}, a[2] == "wall");
                         else if (what == "sculpt") editor_.sculpt({f(2), f(3)}, f(4));
                         else if (what == "height" && a.size() > 4) editor_.shapeCommand("height", {static_cast<int>(f(2)), static_cast<int>(f(3))}, f(4), a.size() > 5 && a[5] == "ceiling");
                         else if (what == "slope" && a.size() > 5) {
                             editor_.shapeCommand("slope", {static_cast<int>(f(2)), static_cast<int>(f(3))}, a.size() > 6 ? f(6) : -0.5f);
                             editor_.shapeCommand("slope", {static_cast<int>(f(4)), static_cast<int>(f(5))}, a.size() > 6 ? f(6) : -0.5f);
                         } else if (what == "chamfer" && a.size() > 4) editor_.shapeCommand("chamfer:" + a[4], {static_cast<int>(f(2)), static_cast<int>(f(3))}, 0.0f);
                         else if (what == "storey") { // edit storey [n | add [height]]
                             if (a.size() > 2 && a[2] == "add") editor_.addStorey(f(3));
                             else if (a.size() > 2) editor_.setStorey(static_cast<int>(f(2)));
                             out += editor_.status() + "\n";
                         }
                         else if (what == "grow") editor_.grow(static_cast<int>(f(2)), a.size() > 3 ? a[3][0] : 0);
                         else if (what == "start") { // edit start [x z [yaw]]: the player start (no args: below the camera)
                             const dangine::Camera& cam = player_.camera();
                             glm::vec3 at = cam.position;
                             if (a.size() > 3) at = {f(2), 0.0f, f(3)};
                             else if (const auto down = editor_.castRay(cam.position, {0.0f, -1.0f, 0.0f}, 200.0f)) at = down->point;
                             const float yaw = a.size() > 4 ? f(4) : glm::degrees(cam.yaw);
                             if (!editor_.setPlayerStart(at, yaw)) out += editor_.status() + "\n";
                             if (const auto s = editor_.playerStart())
                                 out += std::format("start {:.2f} {:.2f} {:.2f} yaw {:.0f}\n", s->position.x, s->position.y, s->position.z, s->yawDeg);
                         }
                         else if (what == "undo") editor_.undo();
                         else if (what == "redo") editor_.redo();
                         else if (what == "save") {
                             std::string msg;
                             editor_.save(a.size() > 2 ? a[2] : "", msg);
                             out += msg + "\n";
                         } else if (what == "aim") {
                             const dangine::Camera& cam = player_.camera();
                             const auto hit = editor_.castRay(cam.position, cam.forward());
                             out += std::format("entity {} block {}\n", editor_.pickEntity(cam.position, cam.forward()),
                                               editor_.pickBlock(cam.position, cam.forward()));
                             if (hit) out += std::format("hit {:.2f} {:.2f} {:.2f} tile {} {} wall {}\n", hit->point.x, hit->point.y,
                                                         hit->point.z, hit->tile.x, hit->tile.y, hit->wall ? 1 : 0);
                         }
                         editor_.flush(); // tests see the rebuilt level at once
                         if (what == "bounds" || what == "grow" || what == "paint") out += editor_.bounds() + "\n";
                         out += std::format("editing {} selected {} entities {} dirty {}\n", editor_.active() ? 1 : 0,
                                            editor_.selected(), editor_.entityCount(), editor_.dirty() ? 1 : 0);
                     });
        c.addCommand("look", "what the crosshair is on (exhibit label and use prompt)",
                     [this](const Console::Args&, std::string& out) {
                         const std::string t = lookText(ctx_);
                         out += t.empty() ? "nothing" : t;
                     });
        c.addCommand("menu", "menu [open|close|settings|debug|choose <item>]: the title/pause menu",
                     [this](const Console::Args& a, std::string& out) {
                         const std::string what = a.size() > 1 ? a[1] : "open";
                         if (what == "open") menu_.open(dangine::Menu::Screen::Main, started_);
                         else if (what == "debug") menu_.open(dangine::Menu::Screen::Debug, started_);
                         else if (what == "settings") menu_.open(dangine::Menu::Screen::Settings, started_);
                         else if (what == "close") closeMenu();
                         else if (what == "choose" && a.size() > 2) {
                             std::string item;
                             for (std::size_t i = 2; i < a.size(); ++i) item += (i > 2 ? " " : "") + a[i];
                             apply(menu_.choose(item));
                         }
                         static constexpr const char* kStates[] = {"closed", "main", "settings", "debug"};
                         const char* state = kStates[static_cast<int>(menu_.screen())];
                         out += std::format("menu: {}\n", state);
                     });
        // Debug / cheats (also on the Debug screen: Esc > Debug, or F3).
        c.addCommand("god", "toggle god mode: nothing hurts you", [](const Console::Args&, std::string& out) {
            toggle("sb_god");
            out += std::format("god mode {}\n", onOff(dangine::cvars().find("sb_god")->asBool()));
        });
        c.addCommand("infammo", "toggle infinite arrows", [](const Console::Args&, std::string& out) {
            toggle("sb_infinite_ammo");
            out += std::format("infinite ammo {}\n", onOff(dangine::cvars().find("sb_infinite_ammo")->asBool()));
        });
        c.addCommand("freeze", "toggle frozen monsters (they stand still and do not attack)",
                     [](const Console::Args&, std::string& out) {
                         toggle("sb_freeze_ai");
                         out += std::format("monsters frozen {}\n", onOff(dangine::cvars().find("sb_freeze_ai")->asBool()));
                     });
        c.addCommand("wireframe", "toggle drawing the world as lines", [](const Console::Args&, std::string& out) {
            toggle("r_wireframe");
            out += std::format("wireframe {}\n", onOff(dangine::cvars().find("r_wireframe")->asBool()));
        });
        c.addCommand("giveall", "every weapon (past the 3 slots: a cheat), 99 arrows, 50 shells, 200 spikes, 30 rockets, 5 potions and 50 gems", [this](const Console::Args&, std::string& out) {
            for (const WeaponDef& w : weaponDefs()) giveWeapon(ctx_, w.id, true);
            giveItem(ctx_, "arrows", 99);
            giveItem(ctx_, "shells", 50);
            giveItem(ctx_, "spikes", 200);
            giveItem(ctx_, "rockets", 30);
            giveItem(ctx_, "potion", 5);
            giveItem(ctx_, "gem", 50);
            out += "all weapons and ammo\n";
        });
        c.addCommand("heal", "back to full health", [this](const Console::Args&, std::string& out) {
            if (Health* h = ctx_.scene.registry.get<Health>(ctx_.scene.playerEntity)) h->hp = h->max;
            out += "healed\n";
        });
        c.addCommand("maxlevel", "jump to the level cap (5)", [this](const Console::Args&, std::string& out) {
            const Experience* x = ctx_.scene.registry.get<Experience>(ctx_.scene.playerEntity);
            const int need = xpForLevel(kMaxPlayerLevel) - (x ? x->xp : 0);
            if (need > 0) giveXp(ctx_, need, "granted");
            out += std::format("level {}\n", kMaxPlayerLevel);
        });
        c.addCommand("killall", "every monster in the level dies (bounties and drops as usual)",
                     [this](const Console::Args&, std::string& out) {
                         int n = 0;
                         ctx_.scene.registry.each<Brain, Health>([&](dangine::Entity, Brain&, Health& h) { h.hp = 0.0f; ++n; });
                         out += std::format("{} monsters slain\n", n);
                     });
        c.addCommand("doc_commands", "doc_commands [file]: write every command and setting to a Markdown file",
                     [](const Console::Args& a, std::string& out) {
                         const std::string path = a.size() > 1 ? a[1] : "COMMANDS.md";
                         out += dangine::writeCommandDoc(path, kCommandsIntro) ? std::format("wrote {}\n", path) : std::format("cannot write {}\n", path);
                     });
        c.addCommand("quests", "show the quest journal", [this](const Console::Args&, std::string& out) {
            out += dangine::questJournal(ctx_.scene, quests_);
        });
        c.addCommand("hurt", "hurt <hp>: take damage (testing the well and potions)",
                     [this](const Console::Args& a, std::string& out) {
                         Health* h = ctx_.scene.registry.get<Health>(ctx_.scene.playerEntity);
                         if (!h || a.size() < 2) return;
                         h->hp = std::max(1.0f, h->hp - std::stof(a[1]));
                         out += std::format("hp {:.0f}\n", h->hp);
                     });
        c.addCommand("drink","drink a healing potion (Q)", [this](const Console::Args&, std::string& out) {
            out += drinkPotion(ctx_) ? "drank\n" : "no\n";
        });
        c.addCommand("say", "say <text>: print a line in the HUD message log",
                     [this](const Console::Args& a, std::string& out) {
                         std::string text;
                         for (std::size_t i = 1; i < a.size(); ++i) text += (i > 1 ? " " : "") + a[i];
                         hud_.message(text);
                         out += "ok\n";
                     });
        dangine::addDialogueCommands(ctx_.scene);
        c.addCommand("noclip", "toggle flying through walls (N)", [this](const Console::Args&, std::string& out) {
            player_.setNoclip(!player_.noclip());
            out += player_.noclip() ? "noclip on\n" : "noclip off\n";
        });
        c.addCommand("cam_look", "cam_look yaw pitch (degrees; yaw 0 = north/-Z, 90 = west/-X)",
                     [this](const Console::Args& a, std::string& out) {
                         if (a.size() < 3) {
                             out += "usage: cam_look yaw pitch\n";
                             return;
                         }
                         player_.lookAngles(std::stof(a[1]), std::stof(a[2]));
                         out += "ok\n";
                     });
    }

    dangine::ChunkStreamer chunks_; // the overworld terrain chunks (ctx_.chunks)
    dangine::Player player_;
    Hud hud_;
    GameContext ctx_;
    dangine::QuestBook quests_;
    dangine::ConversationBook conversations_;
    double time_ = 0.0;
    int bubbles_ = 0; // speech bubbles drawn last frame
    int staticsDrawn_ = 0, staticsCulled_ = 0; // level meshes, last frame (drawWorld)
    dangine::AreaCull cull_;                            // portal culling, last frame (area_cull.h)
    bool playing_ = false;     // the editor exe's Play is running
    std::string playLevel_;    // the level being edited when Play started
    glm::vec3 playFeet_{0.0f};
    float playYaw_ = 0.0f, playPitch_ = 0.0f;
    dangine::CVar* showHud_ = nullptr;
    dangine::CVar* showFps_ = nullptr;
    dangine::CVar* fov_ = nullptr;
    dangine::Editor editor_{ctx_.scene, sandboxEditorHooks()};
    dangine::Thumbnails thumbs_;
    std::string thumbsSheet_; // thumbs_test: contact sheet to write next frame
    std::string gameFullscreen_ = "0"; // the game's r_fullscreen, kept for its settings file (editor exe)
    bool launcher_ = false;            // dangine-editor: opens in the editor
    bool launched_ = false;
    dangine::CVar* edLevel_ = nullptr;
    dangine::CVar* haze_ = nullptr;
    dangine::CVar* lightBands_ = nullptr;
    dangine::CVar* brightness_ = nullptr;
    dangine::CVar* cullStatics_ = nullptr;
    dangine::CVar* god_ = nullptr;
    dangine::CVar* infiniteAmmo_ = nullptr;
    dangine::CVar* freezeAI_ = nullptr;
    dangine::CVar* invertY_ = nullptr;
    dangine::Menu menu_;
    dangine::CVar* intro_ = nullptr;
    bool started_ = false;         // a game is under way (the menu offers Continue)
    bool scripted_ = false;        // a test script runs the show: no title menu, no settings file
    bool settingsTouched_ = false; // save on leaving the settings screen
    dangine::CVar* testPattern_ = nullptr;
    dangine::CVar* mouseSensitivity_ = nullptr;
    bool levelOk_ = false;
};

} // namespace

int runSandbox(int argc, char** argv, bool editor) {
    dangine::setSourceAssets(SANDBOX_SOURCE_ASSETS); // the editor saves levels there too
    Sandbox app(editor);
    dangine::AppConfig config;
    config.title = editor ? "DANgine Editor" : "DANgine Sandbox";
    config.maximized = editor;
    config.imguiLayoutFile = editor ? "editor_layout.ini" : "game_layout.ini"; // docked panels, their sizes
    return dangine::run(app, config, argc, argv);
}
