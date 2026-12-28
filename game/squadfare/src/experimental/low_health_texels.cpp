#include "experimental/low_health_texels.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/cvar.h>
#include <dangine/scene.h>
#include <dangine/devtools.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>

namespace squadfare {

using namespace dangine;

namespace {
CVar* g_on = nullptr;
CVar* g_floor = nullptr;
float g_k = 1.0f;        // the multiplier now
float g_chosen = 1.0f;   // the density Y / H (or the editor) chose
float g_written = -1.0f; // what this wrote to pc_res_scale last (-1: nothing yet)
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
    g_on = cvars().add("sf_lowhp_texels", "1", "Squadfare (experimental): below 50% health the world's texels grow, down to sf_lowhp_floor of the density at 0%");
    g_floor = cvars().add("sf_lowhp_floor", "0.25", "Squadfare (experimental): the density multiplier at 0% health (0.25: texels 4x bigger)");
    watch("sf_lowhp_k", [] { return g_k; }, "experimental low-health texels: the density multiplier now (1 above 50% health)");
}

void lowHealthTexels(Scene& scene) {
    CVar* res = cvars().find("pc_res_scale");
    if (!res) return;
    // Changed by someone else (Y / H, the editor's slider) since last frame: that is the new choice.
    if (g_written < 0.0f || std::abs(res->asFloat() - g_written) > 1e-4f) g_chosen = res->asFloat() / std::max(g_k, 0.01f);
    float k = 1.0f;
    if (g_on && g_on->asBool()) {
        if (const combat::Health* h = scene.registry.get<combat::Health>(scene.playerEntity); h && h->max > 0) {
            const float life = std::clamp(static_cast<float>(h->value) / static_cast<float>(h->max), 0.0f, 1.0f);
            const float lo = std::clamp(g_floor ? g_floor->asFloat() : 0.25f, 0.01f, 1.0f);
            k = life >= 0.5f ? 1.0f : lo + (1.0f - lo) * (life / 0.5f);
        }
    }
    g_k = k;
    const float want = g_chosen * k;
    if (std::abs(want - res->asFloat()) > 1e-4f) cvars().set("pc_res_scale", std::format("{:.4f}", want));
    g_written = cvars().find("pc_res_scale")->asFloat();
}

} // namespace squadfare
