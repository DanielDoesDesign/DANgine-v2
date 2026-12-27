#include "camera/zoom_keys.h"

#include "agents/input/key_cvar.h"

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
KeyCvar zoomInKey{"sf_key_zoom_in"};
KeyCvar zoomOutKey{"sf_key_zoom_out"};
KeyCvar resUpKey{"sf_key_res_up"};
KeyCvar resDownKey{"sf_key_res_down"};

bool held(KeyCvar& k) {
    const auto key = k.get();
    return key && input().down(*key);
}
} // namespace

void registerZoomKeys() {
    CVarRegistry& cv = cvars();
    cv.add("sf_key_zoom_in", "T", "Squadfare: held, zooms in (the source's zoom_in)");
    cv.add("sf_key_zoom_out", "G", "Squadfare: held, zooms out (the source's zoom_out)");
    cv.add("sf_key_res_up", "Y", "Squadfare: held, one internal line fewer a frame: chunkier texels (the source's t_up)");
    cv.add("sf_key_res_down", "H", "Squadfare: held, one internal line more a frame: finer texels (the source's t_down)");
}

void zoomKeys(pixelcam::PixelCamera& camera, float dt) {
    if (held(zoomInKey)) camera.zoomBy(-kZoomStep * dt);
    else if (held(zoomOutKey)) camera.zoomBy(kZoomStep * dt);
    const int lines = (held(resUpKey) ? -1 : 0) + (held(resDownKey) ? 1 : 0);
    if (lines == 0) return;
    if (CVar* res = cvars().find("pc_res_scale"))
        cvars().set("pc_res_scale", std::format("{:.4f}", std::clamp(res->asFloat() + lines / kBaseLines, 0.25f, 2.0f)));
}

} // namespace squadfare
