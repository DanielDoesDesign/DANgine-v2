// The editor's ortho views, drawn with Blend2D: the level as thin lines from its data (walls,
// terrain contours and sections, blocks, entities, the camera), never a render of the game.
#include "editor.h"

#include "components.h"
#include "player.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

using json = nlohmann::ordered_json;

BLRgba32 rgba(int r, int g, int b, int a = 255) {
    return BLRgba32(static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b), static_cast<uint32_t>(a));
}

} // namespace

void Editor::trackCamera(float dt) {
    const glm::vec3 p = ctx_.player->camera().position;
    if (glm::length(p - camLast_) > 0.002f) {
        camStill_ = 0.0f;
    } else if ((camStill_ += dt) > 0.2f) { // at rest: the ortho views' crosshair goes here
        camRest_ = glm::round(p * 100.0f) / 100.0f;
        camRestFwd_ = glm::round(ctx_.player->camera().forward() * 20.0f) / 20.0f;
        camRestValid_ = true;
    }
    camLast_ = p;
}

void Editor::ensureGeometry() {
    if (geometryFor_ == reloads_) return;
    geometryFor_ = reloads_;
    geometry_.clear();
    if (ctx_.map) geometry_ = gridOutlines(*ctx_.map);
    if (ctx_.terrain) {
        const dangine::Heightfield& hf = *ctx_.terrain;
        float lo = 1e9f, hi = -1e9f;
        for (const float h : hf.heights) lo = std::min(lo, h), hi = std::max(hi, h);
        // About 12 contour levels over the terrain's range, at a round interval.
        float interval = 0.25f;
        while ((hi - lo) / interval > 12.0f) interval *= 2.0f;
        for (auto&& part : {terrainContours(hf, interval), terrainProfiles(hf, 4), terrainOutline(hf)}) {
            geometry_.insert(geometry_.end(), part.begin(), part.end());
        }
    }
}

void Editor::paintOrtho(OrthoView& v, int w, int h, float k) {
    BLContext& c = v.canvas.begin(w, h);
    const double mx = w * 0.5, my = h * 0.5, s = v.scale * k;
    // World -> canvas pixels, on pixel centres so axis lines stay one pixel wide.
    const auto px = [&](const glm::vec3& p) {
        return BLPoint(std::round(mx + (glm::dot(p, v.u) - v.centre.x) * s - 0.5) + 0.5,
                       std::round(my + (glm::dot(p, v.v) - v.centre.y) * s - 0.5) + 0.5);
    };
    c.fillAll(rgba(16, 18, 24));
    c.setStrokeWidth(1.0);
    { // grid: lines at least 10 px apart, every 8th brighter, the world axes blue
        double step = 0.25;
        while (step * s < 10.0 * k) step *= 2.0;
        BLPath minor, major, axes;
        for (int axis = 0; axis < 2; ++axis) {
            const double half = (axis == 0 ? w : h) * 0.5 / s, centre = v.centre[axis];
            for (double g = std::floor((centre - half) / step) * step; g <= centre + half; g += step) {
                const double at = std::round((axis == 0 ? mx : my) + (g - centre) * s - 0.5) + 0.5;
                const long n = std::lround(g / step);
                BLPath& path = std::abs(g) < step * 0.5 ? axes : n % 8 == 0 ? major : minor;
                if (axis == 0) path.moveTo(at, 0), path.lineTo(at, h);
                else path.moveTo(0, at), path.lineTo(w, at);
            }
        }
        c.strokePath(minor, rgba(255, 255, 255, 12));
        c.strokePath(major, rgba(255, 255, 255, 34));
        c.strokePath(axes, rgba(70, 100, 170, 170));
    }
    { // walls and terrain, one path per kind of line
        ensureGeometry();
        const CadView view = std::abs(v.v.y) < 0.5f ? CadView::Top : std::abs(v.u.x) > 0.5f ? CadView::Front : CadView::Side;
        constexpr int kKinds = 9;
        BLPath paths[kKinds];
        for (const CadSegment& seg : geometry_) {
            if (seg.kind >= kKinds || !cadShowIn(static_cast<CadKind>(seg.kind), view)) continue;
            paths[seg.kind].moveTo(px(seg.a));
            paths[seg.kind].lineTo(px(seg.b));
        }
        const BLRgba32 colors[kKinds] = {
            rgba(205, 215, 235, 230), // Wall
            rgba(205, 215, 235, 120), // WallVertical
            rgba(110, 170, 120, 90),  // Contour
            rgba(140, 205, 150, 190), // ContourMajor
            rgba(110, 175, 125, 120), // ProfileX
            rgba(110, 175, 125, 120), // ProfileZ
            rgba(160, 210, 165, 220), // TerrainOutline
            rgba(230, 150, 90, 220),  // Block
            rgba(230, 150, 90, 150),  // BlockVertical
        };
        for (int i = 0; i < kKinds; ++i) {
            if (!paths[i].empty()) c.strokePath(paths[i], colors[i]);
        }
    }
    { // blocks, from the document (they change as you drag them); the selected one gold
        BLPath normal, chosen;
        int i = 0;
        for (const json& b : doc_.value("blocks", json::array())) {
            BLPath& path = blockSel_ && selected_ == i++ ? chosen : normal;
            for (const auto& [a, e] : blockEdges(b)) path.moveTo(px(a)), path.lineTo(px(e));
        }
        c.strokePath(normal, rgba(230, 150, 90, 220));
        c.setStrokeWidth(1.6 * k);
        c.strokePath(chosen, rgba(255, 205, 80));
        c.setStrokeWidth(1.0);
    }
    BLFont font;
    const bool text = uiFont(11.0f * k, font);
    // Entities: a dot coloured by what they are, named when zoomed in; the selected one ringed.
    ctx_.registry.each<LevelRef, Transform>([&](dangine::Entity e, LevelRef& ref, Transform& tr) {
        const BLPoint p = px(tr.position + glm::vec3(0.0f, 0.4f, 0.0f));
        const bool sel = !blockSel_ && selected_ == ref.index;
        const BLRgba32 color = ctx_.registry.get<LightSource>(e) ? rgba(255, 210, 90) : ctx_.registry.get<Brain>(e) ? rgba(255, 90, 80)
                             : ctx_.registry.get<Pickup>(e) ? rgba(90, 210, 255) : rgba(120, 220, 140);
        c.fillCircle(p.x, p.y, (sel ? 4.5 : 3.0) * k, color);
        if (sel) {
            c.setStrokeWidth(1.5 * k);
            c.strokeCircle(p.x, p.y, 8.0 * k, rgba(255, 205, 80));
            c.setStrokeWidth(1.0);
        }
        const Name* name = ctx_.registry.get<Name>(e);
        if (text && name && v.scale > 28.0f) c.fillUtf8Text(BLPoint(p.x + 6 * k, p.y - 4 * k), font, name->kind.c_str(), SIZE_MAX, rgba(200, 200, 200, 160));
    });
    { // the camera: a crosshair through where it came to rest (a 3D reference across the views)
        // and the live camera with the way it looks
        if (camRestValid_) {
            const BLPoint r = px(camRest_);
            BLPath cross;
            cross.moveTo(r.x, 0), cross.lineTo(r.x, h);
            cross.moveTo(0, r.y), cross.lineTo(w, r.y);
            c.strokePath(cross, rgba(90, 220, 230, 110));
            if (text) {
                const std::string label = std::format("{:.2f}, {:.2f}, {:.2f}", camRest_.x, camRest_.y, camRest_.z);
                c.fillUtf8Text(BLPoint(r.x + 5 * k, r.y - 5 * k), font, label.c_str(), SIZE_MAX, rgba(90, 220, 230, 200));
            }
        }
        // (at rest: the views redraw when the camera stops, not while it flies)
        const BLPoint a = px(camRest_), f = px(camRest_ + camRestFwd_ * 1.5f);
        c.strokeCircle(a.x, a.y, 4.0 * k, rgba(255, 255, 255, 210));
        c.strokeLine(a.x, a.y, f.x, f.y, rgba(255, 255, 255, 210));
    }
    if (text) c.fillUtf8Text(BLPoint(6 * k, 14 * k), font, std::format("{}   {:.1f} px/m", v.name, v.scale).c_str(), SIZE_MAX, rgba(150, 200, 255, 230));
    v.canvas.end(*renderer_);
}
