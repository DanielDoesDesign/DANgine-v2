#pragma once
// Squadfare's game layer (docs/design/SQUADFARE.md): everything the final game plays, and nothing of
// the editor (src/editor/ adds that in debug builds; the build checks that no file here includes it).
// The player is an agent (agents/agent_factory.h) moving by Squadfare's rules (agents/movement/) under
// the camera rig (Q/E turn, Up/Down pitch, the mouse a free cursor), seen through the pixel camera
// (the engine's pixel camera); combat (combat/combat.h); the match loop arrives in later steps.
#include "agents/weapon/aim_controller.h"
#include "camera/auto_zoom.h"
#include "combat/combat.h"
#include "buildings/placement.h"
#include "interaction/interaction.h"
#include "ui/panels/building_menu/building_menu.h"
#include "ui/screens/station_screen.h"
#include "interaction/carry.h"
#include "match/match.h"
#include "game_types/team_game.h"
#include "agents/movement/move_rules.h"
#include "navigation/tile_navigation.h"
#include "camera/observer.h"
#include "ui/panels/hud/hud_panel.h"
#include "ui/panels/match/match_panels.h"
#include "scenes/loading_state.h"

#include <dangine/area_cull.h>
#include <dangine/cvar.h>
#include <dangine/flowfield/flow_demo.h>
#include <dangine/flowfield/flow_fields.h>
#include <dangine/game.h>
#include <dangine/scene_machine.h>
#include <dangine/ui/panel_manager.h>
#include <dangine/occupancy/occupancy.h>
#include <dangine/pixelcam/pixel_camera.h>

#include <glm/vec3.hpp>
#include <optional>
#include <string>

namespace squadfare {

// The level state (docs/engine/scenes.md): a Squadfare level, built into its own scene on entry and
// freed with it. It owns everything a level runs on: the pixel camera, the flow fields and occupancy
// grid, the match, the HUD and the screens over it.
class LevelState final : public dangine::SceneState {
public:
    LevelState(dangine::GameContext& ctx, LevelLoad& load) : ctx_(&ctx), load_(&load) {}
    void enter(dangine::Scene& scene) override;
    void update(dangine::Scene& scene, float dt) override;
    void render(dangine::Scene& scene, dangine::SceneFrame& f) override;
    bool wantsMouseCapture() const override { return false; } // aimed with the free cursor
    bool freeCursor() const override { return true; }
    // The carry, the station; else the paused state.
    bool onEscape(dangine::Scene&) override {
        if (carry_.escape() || station_.escape()) return true;
        return levelOk_ && ctx_->scenes.go("paused");
    }

private:
    void drawHud(dangine::Renderer& r); // the screen layer: title, zoom, jetpack fuel
    void updateView(float dt); // the camera rig and the player's body under it
    glm::vec3 playerFeet() const;
    // The background camera (nobody possessed: pre-game, post-game): pulled way back, pc_zoom at sf_zoom_max (where G
    // stops); the player's zoom back when someone is possessed again.
    void backgroundView(bool on);
    bool background_ = false;
    std::string playZoom_; // pc_zoom before the background camera took it
    // The game mode's create_player: the player agent at `feet`, possessed (agent_factory.h), its tracker.
    void spawnPlayer(dangine::Scene& s, const glm::vec3& feet, const PlayerArchetype* archetype); // the player entity's position (its Body's feet)

    dangine::GameContext* ctx_ = nullptr;
    LevelLoad* load_ = nullptr; // the loading state builds the level into this state's scene (enter asks for it)
    dangine::Scene* scene_ = nullptr; // its own scene (enter)
    dangine::pixelcam::PixelCamera pixelCamera_;
    MoveRules playerRules_; // the movement table's row "agent" (assets/agents/agent.json)
    dangine::flowfield::FlowFields flow_;                 // flow fields (dangine_flowfield); terrain from the tiles after step 8
    dangine::flowfield::FlowDemo flowDemo_{flow_};        // ff_demo: a demo terrain and mover (tests, MCP)
    dangine::AreaCull cull_;
    std::optional<glm::vec3> pointerOnLevel_; // the mouse's ray on the level (this tick): the build menu's ghost (G_GhostPlacer)
    Combat combat_; // step 14: weapons, loot, particles
    MatchPanels matchPanels_; // the pre-game panel (READY, then the countdown) and the post-game panel (ui/panels/match/)
    dangine::ui::PanelManager hudPanels_; // the HUD panel (hudUI.gd: currency, status, weapon slots, timer; ui/panels/hud/)
    dangine::ui::PanelManager sharpPanels_; // the weapon HUD (weapons.rml) and the HUD log (log.rml): high resolution, their Inter text sharp
    HudSource hudSource_;                 // what their mediators read, kept current in drawHud
    Observer observer_;   // dead: the camera on an ally, a click respawns (camera/observer.h)
    TeamGame teamGame_;   // War: both teams through the agent factory (game_types/)
    Match match_;         // TowerD: pre-game, countdown, running, won / lost (match/match.h)
    StationScreen station_; // the inventory station's loadout screen
    Interaction interaction_; // E: the interactables (interaction/interaction.h)
    BuildingMenus buildingMenus_; // the quick menus over buildings (ui/panels/building_menu)
    Placement placement_; // B: build turrets with the team's gold (buildings/placement.h)
    Carry carry_;         // hold E over a carryable: carry it, place it with the ghost (interaction/carry.h)
    double time_ = 0.0;
    bool levelOk_ = false;
    std::vector<std::pair<std::string, std::string>> startSettings_; // LevelLoad::settings, set by takeLoad
    void takeLoad(); // the loading state's result, once it is back
    void syncMoveRules(); // the movement table changed (the studio's edits): the player takes it now
    std::uint64_t movementVersion_ = 0;
    std::string startVisual_; // the level's player_start "visual" (empty: sf_visual)
    bool viewDrawn_ = false; // the pixel camera has drawn a frame (its unsnapped camera aims the cursor)
    dangine::Camera aimCamera() const; // the camera the picture was drawn with: the mouse's ray goes through it
    AutoZoom autoZoom_;      // the camera keeps the aim spot in frame and pulls back with speed (camera/auto_zoom.h)
    dangine::Occupancy occ_; // many movers (dangine_occupancy): the grid and the probed bodies' ground
    TileNavigation nav_;     // tile levels feed occ_ and flow_; the mobs' flow field towards the player
    double tickMs_ = 0.0;    // update's time last tick (watch sf_tick_ms)
    dangine::CVar* wakeRadius_ = nullptr; // sf_wake_radius
};

// The window and ImGui layout settings, for the game (studio false) or the studio.

} // namespace squadfare
