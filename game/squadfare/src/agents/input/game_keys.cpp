#include "agents/input/game_keys.h"

#include <dangine/bindings.h>

namespace squadfare {

void registerGameKeys() {
    dangine::registerBindings({
        {"sf_key_fire", "Fire", "Mouse 1"},
        {"sf_key_jet", "Jetpack (held)", "Mouse 2"},
        {"sf_key_dodge", "Dodge", "Mouse 5"},
        {"sf_key_melee", "Melee lunge", "F"},
        {"sf_key_place", "Placement mode", "Mouse 4"},
        {"sf_key_interact", "Interact", "E"},
        {"sf_key_store", "Store the carried item", "G"},
        {"sf_key_camera_rotate", "Hold to turn the camera (then A / D)", "Q"},
        {"sf_key_next_gun", "Next gun", "="},
        {"sf_key_prev_gun", "Previous gun", "-"},
        {"sf_key_zoom_in", "Zoom in (held)", "T"},
        {"sf_key_zoom_out", "Zoom out (held)", "G"},
        {"sf_key_res_up", "Chunkier texels (held)", "Y"},
        {"sf_key_res_down", "Finer texels (held)", "H"},
    });
}

} // namespace squadfare
