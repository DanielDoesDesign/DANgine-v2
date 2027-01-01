#include "agents/input/game_keys.h"

namespace squadfare {

namespace {
GameActions g_actions;
} // namespace

void registerGameKeys() {
    const std::vector<dangine::Action> a = dangine::registerBindings({
        {.cvar = "sf_key_fire", .label = "Fire", .key = "Mouse 1", .pad = "Pad RT", .intent = "shoot"},
        {.cvar = "sf_key_jet", .label = "Jetpack (held)", .key = "Mouse 2", .pad = "Pad LT", .intent = "jet"},
        {.cvar = "sf_key_dodge", .label = "Dodge", .key = "Mouse 5", .pad = "Pad East", .intent = "dodge"},
        {.cvar = "sf_key_melee", .label = "Melee lunge", .key = "F", .pad = "Pad West", .intent = "melee"},
        {.cvar = "sf_key_place", .label = "Placement mode", .key = "Mouse 4", .pad = "Pad Back", .intent = "place"},
        {.cvar = "sf_key_interact", .label = "Interact", .key = "E", .pad = "Pad North", .intent = "interact"},
        {.cvar = "sf_key_store", .label = "Store the carried item", .key = "G", .pad = "Pad Left", .intent = "store"},
        {.cvar = "sf_key_camera_rotate", .label = "Hold to turn the camera (then left / right)", .key = "Q", .pad = "Pad R3"},
        {.cvar = "sf_key_next_gun", .label = "Next gun", .key = "=", .pad = "Pad RB", .intent = "next_gun"},
        {.cvar = "sf_key_prev_gun", .label = "Previous gun", .key = "-", .pad = "Pad LB", .intent = "prev_gun"},
        {.cvar = "sf_key_zoom_in", .label = "Zoom in (held)", .key = "T", .pad = "Pad Up"},
        {.cvar = "sf_key_zoom_out", .label = "Zoom out (held)", .key = "G", .pad = "Pad Down"},
        {.cvar = "sf_key_res_up", .label = "Chunkier texels (held)", .key = "Y"},
        {.cvar = "sf_key_res_down", .label = "Finer texels (held)", .key = "H"},
        // A building's quick menu (ui/panels/building_menu): its buttons while near it; Interact presses.
        {.cvar = "sf_key_menu_up", .label = "Building menu: up", .key = "Z", .pad = "Pad Up", .intent = "menu_up"},
        {.cvar = "sf_key_menu_down", .label = "Building menu: down", .key = "X", .pad = "Pad Down", .intent = "menu_down"},
        // The source's slot_1..3 (project.godot; 4..8 unbound): the gun in that slot (guns/gun_controller.h).
        {.cvar = "sf_key_slot_1", .label = "Gun slot 1", .key = "1", .intent = "slot_1"},
        {.cvar = "sf_key_slot_2", .label = "Gun slot 2", .key = "2", .intent = "slot_2"},
        {.cvar = "sf_key_slot_3", .label = "Gun slot 3", .key = "3", .intent = "slot_3"},
    });
    g_actions = {.turnCamera = a[7], .zoomIn = a[10], .zoomOut = a[11], .resUp = a[12], .resDown = a[13], .slot = {a[16], a[17], a[18]}};
}

const GameActions& gameActions() { return g_actions; }

} // namespace squadfare
