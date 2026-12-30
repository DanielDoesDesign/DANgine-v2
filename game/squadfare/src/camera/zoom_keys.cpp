#include "camera/zoom_keys.h"

#include "agents/input/game_keys.h"

#include <dangine/input_commands.h>

#include <dangine/cvar.h>
#include <dangine/input.h>
#include <dangine/pixelcam/pixel_camera.h>

#include <algorithm>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
constexpr float kZoomStep = 2.0f;   // TexelatedCamera.zoom_level_step: levels a second
constexpr float kBaseLines = 270.0f; // TexelatedCamera BASE_HEIGHT: one line of the base frame
bool held(Action a) { return playerActions(0).held(a); } // the player's own actions (game_keys.h)
} // namespace

void registerZoomKeys() {
    // The keys are bindings (agents/input/game_keys.h).
}

void zoomKeys(pixelcam::PixelCamera& camera, float dt, bool padTaken) {
    const GameActions& a = gameActions();
    // padTaken: the controller's buttons belong to something else (a building's quick menu has the
    // D-pad), so only the keyboard keys zoom.
    const auto zoomHeld = [&](Action z) {
        if (!padTaken) return held(z);
        const Key k = boundKey(z);
        return static_cast<int>(k) != 0 && input().down(k);
    };
    if (zoomHeld(a.zoomIn)) camera.zoomBy(-kZoomStep * dt);
    else if (zoomHeld(a.zoomOut)) camera.zoomBy(kZoomStep * dt);
    const int lines = (held(a.resUp) ? -1 : 0) + (held(a.resDown) ? 1 : 0);
    if (lines == 0) return;
    if (CVar* res = cvars().find("pc_res_scale"))
        cvars().set("pc_res_scale", std::format("{:.4f}", std::clamp(res->asFloat() + lines / kBaseLines, 0.25f, 2.0f)));
}

} // namespace squadfare
