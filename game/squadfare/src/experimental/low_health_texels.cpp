#include "experimental/low_health_texels.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/scene.h>
#include <dangine/devtools.h>
#include <dangine/pixelcam/pixel_camera.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
CVar* g_on = nullptr;
CVar* g_lines = nullptr;
CVar* g_start = nullptr;
float g_k = 1.0f;        // the multiplier now (what this wrote / what Y / H chose)
float g_shown = 0.0f;    // the lines it asks for now (0: untouched)
float g_chosen = 1.0f;   // the density Y / H (or the editor) chose
float g_written = -1.0f; // what this wrote to pc_res_scale last (-1: nothing yet)
CVar* g_maxContrast = nullptr;
float g_c = 1.0f;              // the contrast multiplier now
float g_chosenC = 1.0f;        // r_contrast as set by hand
float g_writtenC = -1.0f;      // what this wrote to r_contrast last
} // namespace

void registerLowHealthTexels(Scene& scene) {
    Scene* s = &scene;
    console().addCommand("sf_hp", "sf_hp <percent>: set the player's health (to try the experimental low-health texels)",
                         [s](const Console::Args& a, std::string& out) {
                             combat::Health* h = s->registry.get<combat::Health>(s->playerEntity);
                             if (!h || a.size() < 2) return void(out += "usage: sf_hp <percent> (the player needs health)\n");
                             h->value = std::clamp(static_cast<int>(std::lround(std::strtof(a[1].c_str(), nullptr) * 0.01f * static_cast<float>(h->max))), 1, h->max);
                             out += std::format("player health {} / {}\n", h->value, h->max);
                         });
    g_on = cvars().add("sf_lowhp_texels", "1", "Squadfare (experimental): below sf_lowhp_start health the world's lines fall, on a curve, to sf_lowhp_lines at 0%");
    g_start = cvars().add("sf_lowhp_start", "0.6", "Squadfare (experimental): the health fraction the low-health texels start at");
    g_lines = cvars().add("sf_lowhp_lines", "20", "Squadfare (experimental): the world's shown lines at 0% health");
    g_maxContrast = cvars().add("sf_lowhp_contrast", "4", "Squadfare (experimental): the contrast (r_contrast) at 0% health, on the same curve as the lines");
    watch("sf_lowhp_c", [] { return g_c; }, "experimental low-health texels: the contrast multiplier now (1 above sf_lowhp_start health)");
    watch("sf_lowhp_k", [] { return g_k; }, "experimental low-health texels: the density multiplier now (1 above sf_lowhp_start health)");
    watch("sf_lowhp_lines", [] { return g_shown; }, "experimental low-health texels: the shown lines asked for now (0: untouched)");
}

void lowHealthTexels(Scene& scene, const pixelcam::PixelCamera& camera) {
    CVar* res = cvars().find("pc_res_scale");
    if (!res) return;
    // Changed by someone else (Y / H, the editor's slider) since last frame: that is the new choice.
    if (g_written < 0.0f || std::abs(res->asFloat() - g_written) > 1e-4f) g_chosen = res->asFloat() / std::max(g_k, 0.01f);
    CVar* con = cvars().find("r_contrast");
    if (con && (g_writtenC < 0.0f || std::abs(con->asFloat() - g_writtenC) > 1e-4f)) g_chosenC = con->asFloat() / std::max(g_c, 0.01f);
    float k = 1.0f, cm = 1.0f;
    if (g_on && g_on->asBool()) {
        if (const combat::Health* h = scene.registry.get<combat::Health>(scene.playerEntity); h && h->max > 0) {
            const float life = std::clamp(static_cast<float>(h->value) / static_cast<float>(h->max), 0.0f, 1.0f);
            const float start = std::clamp(g_start ? g_start->asFloat() : 0.6f, 0.01f, 1.0f);
            if (life < start) {
                // Lines shown at this zoom with Y / H's density (pixel_math.h zoomSize: base x 2^zoom x
                // density, up to the cap), falling to sf_lowhp_lines on t^2: steep just under the start,
                // so the first hits show, gentler near the floor.
                const pixelcam::ZoomConfig& cfg = camera.config();
                const float perDensity = cfg.baseHeight * std::exp2(camera.zoom());
                const float full = std::min(perDensity * g_chosen, cfg.maxHeight);
                const float floor = std::clamp(g_lines ? g_lines->asFloat() : 20.0f, cfg.minHeight, full);
                const float t = life / start;
                g_shown = floor + (full - floor) * t * t;
                k = g_shown / std::max(perDensity * g_chosen, 1e-3f);
                const float top = std::max(g_maxContrast ? g_maxContrast->asFloat() : 4.0f, 1.0f);
                cm = top - (top - 1.0f) * t * t; // the same curve: 1 at the start, sf_lowhp_contrast at 0%
            }
        }
    }
    if (k == 1.0f) g_shown = 0.0f;
    g_k = k;
    const float want = g_chosen * k;
    if (std::abs(want - res->asFloat()) > 1e-4f) cvars().set("pc_res_scale", std::format("{:.4f}", want));
    g_written = cvars().find("pc_res_scale")->asFloat();
    g_c = cm;
    if (con) {
        const float wantC = g_chosenC * cm;
        if (std::abs(wantC - con->asFloat()) > 1e-4f) cvars().set("r_contrast", std::format("{:.4f}", wantC));
        g_writtenC = con->asFloat();
    }
}

} // namespace squadfare
