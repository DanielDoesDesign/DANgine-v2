#include "ui/overlays/player_tracker.h"

#include "ui/overlays/overlay_zoom.h"

#include <dangine/cvar.h>
#include <dangine/input.h>
#include <dangine/devtools.h>
#include <dangine/pixelcam/screen_sprite.h>
#include <dangine/scene_node.h>

#include <array>
#include <cstdint>
#include <vector>

namespace squadfare {

using namespace dangine;
using dangine::pixelcam::ScreenSprite;

namespace {

constexpr int kW = 24, kH = 16;     // the picture, in its own pixels
constexpr float kDensity = 1.0f;    // one of its pixels a world texel, as the world's pixel art
constexpr float kAboveHead = 0.5f;  // metres over the feet: close over the head

CVar* g_on = nullptr;
TextureHandle g_texture = 0;
EntityId g_entity = kNoEntity;
Scene* g_scene = nullptr;
const pixelcam::PixelCamera* g_camera = nullptr;

// A speech bubble with a "!" and a pointer down to the head, drawn pixel by pixel.
std::vector<std::uint8_t> bubble() {
    std::vector<std::uint8_t> px(static_cast<std::size_t>(kW * kH * 4), 0);
    const auto set = [&](int x, int y, std::array<std::uint8_t, 4> c) {
        const std::size_t i = static_cast<std::size_t>((y * kW + x) * 4);
        for (int k = 0; k < 4; ++k) px[i + static_cast<std::size_t>(k)] = c[static_cast<std::size_t>(k)];
    };
    const std::array<std::uint8_t, 4> ink{24, 20, 32, 255}, paper{250, 236, 196, 255}, mark{220, 60, 50, 255};
    constexpr int boxH = 12; // the box, then the pointer under it
    for (int y = 0; y < boxH; ++y)
        for (int x = 0; x < kW; ++x) {
            const bool corner = (x == 0 || x == kW - 1) && (y == 0 || y == boxH - 1);
            if (corner) continue;
            const bool edge = x == 0 || x == kW - 1 || y == 0 || y == boxH - 1;
            set(x, y, edge ? ink : paper);
        }
    for (int y = boxH; y < kH; ++y) { // the pointer, narrowing to a pixel
        const int half = kH - 1 - y;
        for (int x = kW / 2 - half - 1; x <= kW / 2 + half; ++x) {
            const bool edge = x == kW / 2 - half - 1 || x == kW / 2 + half || y == kH - 1;
            set(x, y, edge ? ink : paper);
        }
    }
    for (int y = 2; y <= 7; ++y) set(11, y, mark), set(12, y, mark); // the "!"
    set(11, 9, mark), set(12, 9, mark);
    return px;
}

ScreenSprite* sprite() { return g_scene && g_entity != kNoEntity ? g_scene->registry.get<ScreenSprite>(g_entity) : nullptr; }

// The anchor of the tracker this frame, through the pixel camera.
pixelcam::ScreenAnchor anchorNow() {
    const Transform* t = g_scene && g_entity != kNoEntity ? g_scene->registry.get<Transform>(g_entity) : nullptr;
    if (!t || !g_camera) return {};
    return g_camera->anchor(pixelcam::screenSpriteAnchor(*g_scene, *g_camera, g_entity), kDensity, overlayZoom());
}

} // namespace

void registerPlayerTracker(Scene& scene, const pixelcam::PixelCamera& camera) {
    g_scene = &scene;
    g_camera = &camera;
    g_on = cvars().add("sf_tracker", "1", "Squadfare: the test picture over the player's head on the screen layer (H is the source's t_down: no key)");
    watch("sf_tracker_on", [] { const ScreenSprite* s = sprite(); return s && s->visible ? 1.0 : 0.0; }, "Squadfare: the tracker over the player shows");
    watch("sf_tracker_x", [] { return static_cast<double>(anchorNow().at.x); }, "Squadfare: the tracker's anchor on the screen canvas, x");
    watch("sf_tracker_y", [] { return static_cast<double>(anchorNow().at.y); }, "Squadfare: the tracker's anchor on the screen canvas, y");
    watch("sf_tracker_w", [] { return static_cast<double>(anchorNow().scale * kW); }, "Squadfare: the tracker's width on the screen canvas");
}

void spawnPlayerTracker(Scene& scene, Renderer& renderer) {
    if (scene.playerEntity == kNoEntity) return;
    if (!g_texture) {
        const std::vector<std::uint8_t> px = bubble();
        g_texture = renderer.createTexture(kW, kH, px.data());
    }
    g_entity = scene.registry.create();
    scene.registry.add<Transform>(g_entity, {glm::vec3(0.0f, kAboveHead, 0.0f)});
    scene.registry.add<ScreenSprite>(g_entity, {.texture = g_texture,
                                                .size = {static_cast<float>(kW), static_cast<float>(kH)},
                                                .density = kDensity,
                                                .visible = g_on && g_on->asBool()});
    attachChild(scene, scene.playerEntity, g_entity); // it follows the player; destroyed with it
}

void updatePlayerTracker(Scene&) {
    if (!g_on) return;
    if (ScreenSprite* s = sprite()) {
        s->scaleWithZoom = overlayZoom(); // sf_overlay_zoom
        s->colour.a = g_camera ? overlayFade(*g_camera) : 1.0f; // zoomed far out
        s->visible = g_on->asBool() && s->colour.a > 0.0f;
    }
}

void drawPlayerTrackerHud(const Canvas2D& renderer, float x, float y) {
    const bool on = g_on && g_on->asBool();
    renderer.drawText(x, y, on ? "tracker on (sf_tracker)" : "tracker off (sf_tracker)", on ? glm::vec4(0.98f, 0.92f, 0.77f, 1.0f) : glm::vec4(0.55f, 0.55f, 0.6f, 1.0f));
}

} // namespace squadfare
