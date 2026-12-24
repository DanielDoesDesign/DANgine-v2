// The editor's ortho views, drawn with Blend2D: the level as thin lines from its data (walls,
// terrain contours and sections, blocks, entities, the camera), never a render of the game.
#include "editor.h"

#include "components.h"
#include "editor_math.h"
#include "player.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

using json = nlohmann::ordered_json;

BLRgba32 rgba(int r, int g, int b, int a = 255) {
    return BLRgba32(static_cast<uint32_t>(r), static_cast<uint32_t>(g), static_cast<uint32_t>(b), static_cast<uint32_t>(a));
}

glm::vec3 vec3Of(const json& j) { return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()}; }

float round3(float v) { return std::round(v * 1000.0f) / 1000.0f; }

int axisOf(const glm::vec3& d) { return std::abs(d.x) > 0.5f ? 0 : std::abs(d.y) > 0.5f ? 1 : 2; } // a view axis: which world axis

BLRgba32 axisColor(int axis) { return axis == 0 ? rgba(235, 75, 70) : axis == 1 ? rgba(95, 215, 90) : rgba(80, 135, 255); }

// The ortho gizmo's handles (view pixels): 0 the screen-right arrow (the view's u), 1 the
// screen-up arrow (-v), 2 the centre square (both), 3 the yaw ring (Top). Scale uses 0 and 1.
constexpr float kArrow = 60.0f, kRingRadius = 50.0f, kCentre = 6.0f, kSlack = 6.0f;

bool isTop(const glm::vec3& v) { return std::abs(v.y) < 0.5f; } // the view's v (down the screen)

} // namespace

// Gizmo mode shown in this view: Move / Rotate / Scale as int, -1 nothing, -2 a hint (Rotate is
// Top only).
int Editor::orthoGizmoMode(const OrthoView& v) {
    if (!item() || (tool_ != Tool::Select && tool_ != Tool::Block)) return -1;
    if (gizmo_ == Gizmo::Rotate && !isTop(v.v)) return -2;
    return static_cast<int>(gizmo_);
}

// Blocks: the middle of the box; entities: their dot.
glm::vec3 Editor::orthoAnchor() {
    if (json* b = blockSel_ ? item() : nullptr) return vec3Of((*b)["pos"]) + glm::vec3(0.0f, (*b)["size"][1].get<float>() * 0.5f, 0.0f);
    const dangine::Entity e = entityFor(selected_);
    if (const Transform* t = e == dangine::kNoEntity ? nullptr : ctx_.registry.get<Transform>(e)) return t->position + glm::vec3(0.0f, 0.4f, 0.0f);
    const glm::vec2 xz = item() ? entryPos(*item()) : glm::vec2(0.0f);
    return {xz.x, 0.0f, xz.y};
}

// The block's size index a scale handle changes: Y for the screen-up handle in Front / Side, else
// the block's local x or z, whichever lies closer to the handle's screen axis.
int Editor::orthoScaleAxis(const OrthoView& v, int handle) {
    const glm::vec3 dir = handle == 0 ? v.u : -v.v;
    if (std::abs(dir.y) > 0.5f) return 1;
    const json* b = item();
    const float yaw = glm::radians(b ? b->value("yaw", 0.0f) : 0.0f), c = std::cos(yaw), s = std::sin(yaw);
    return std::abs(glm::dot(glm::vec3(c, 0.0f, -s), dir)) >= std::abs(glm::dot(glm::vec3(s, 0.0f, c), dir)) ? 0 : 2;
}

int Editor::orthoGizmoPick(const OrthoView& v, glm::vec2 mouse) {
    const int mode = orthoGizmoMode(v);
    if (mode < 0) return -1;
    const glm::vec3 p = orthoAnchor();
    const glm::vec2 a = (glm::vec2(glm::dot(p, v.u), glm::dot(p, v.v)) - v.centre) * v.scale;
    const glm::vec2 d = mouse - a;
    if (mode == static_cast<int>(Gizmo::Rotate)) return std::abs(glm::length(d) - kRingRadius) < kSlack ? 3 : -1;
    if (mode == static_cast<int>(Gizmo::Move) && std::abs(d.x) <= kCentre + 1.0f && std::abs(d.y) <= kCentre + 1.0f) return 2;
    const bool up = blockSel_ || axisOf(v.v) != 1 || mode == static_cast<int>(Gizmo::Scale); // entities never move in Y
    if (segmentDistance(mouse, a + glm::vec2(kCentre, 0.0f), a + glm::vec2(kArrow + 2.0f, 0.0f)) < kSlack) return 0;
    if (up && segmentDistance(mouse, a - glm::vec2(0.0f, kCentre), a - glm::vec2(0.0f, kArrow + 2.0f)) < kSlack) return 1;
    return -1;
}

// Hover and drag the gizmo; true while it has the mouse (the view's select / drag must not run).
bool Editor::orthoGizmo(OrthoView& v, ImVec2 mid, bool hovered) {
    const ImGuiIO& io = ImGui::GetIO();
    const glm::vec2 mouse(io.MousePos.x - mid.x, io.MousePos.y - mid.y);
    if (orthoGizmoView_ && orthoGizmoView_ != &v) return false; // another view drags
    json* it = item();
    if (orthoGizmoView_ != &v) {
        v.hover = hovered && !orthoDrag_ && !paintDrag_ ? orthoGizmoPick(v, mouse) : -1;
        if (v.hover < 0 || !hovered || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return false;
        orthoGizmoView_ = &v, orthoHandle_ = v.hover;
        dragFrom_ = mouse;
        dragRecorded_ = false;
        orthoStartYaw_ = it->value("yaw", 0.0f);
        scaleStart_ = it->value("scale", 1.0f);
        if (blockSel_) {
            orthoStartPos_ = vec3Of((*it)["pos"]);
            orthoStartSize_ = vec3Of((*it)["size"]);
        } else {
            const glm::vec2 xz = entryPos(*it);
            orthoStartPos_ = {xz.x, 0.0f, xz.y};
        }
        const glm::vec3 p = orthoAnchor();
        const glm::vec2 d = mouse - (glm::vec2(glm::dot(p, v.u), glm::dot(p, v.v)) - v.centre) * v.scale;
        orthoStartAngle_ = std::atan2(d.y, d.x);
        return true;
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || !it) { // released
        orthoGizmoView_ = nullptr, orthoHandle_ = -1;
        return true;
    }
    const auto record = [&] { // one undo step per drag
        if (!dragRecorded_) edit(false), dragRecorded_ = true;
    };
    const bool fine = io.KeyShift;
    const float step = fine ? snap_ * 0.25f : snap_;
    const glm::vec2 d = (mouse - dragFrom_) / v.scale; // metres along screen x and y
    if (orthoHandle_ == 3) { // yaw: the angle swept around the anchor (Top: screen x = X, y = Z)
        const glm::vec3 p = orthoAnchor();
        const glm::vec2 r = mouse - (glm::vec2(glm::dot(p, v.u), glm::dot(p, v.v)) - v.centre) * v.scale;
        if (glm::length(r) < 4.0f) return true;
        const float swept = glm::degrees(std::atan2(r.y, r.x) - orthoStartAngle_);
        float yaw = snapTo(orthoStartYaw_ - swept, fine ? 1.0f : 15.0f); // + yaw turns local +x from +X towards -Z
        yaw = std::fmod(yaw + 540.0f, 360.0f) - 180.0f;
        if (yaw <= -180.0f) yaw += 360.0f;
        if (std::abs(it->value("yaw", 0.0f) - yaw) < 1e-3f) return true;
        record();
        (*it)["yaw"] = yaw;
        if (Transform* t = blockSel_ ? nullptr : ctx_.registry.get<Transform>(entityFor(selected_))) t->yawDeg = yaw;
        changed();
        return true;
    }
    if (gizmo_ == Gizmo::Scale && blockSel_) { // X / Z grow both ways about the centre, Y grows up
        const int axis = orthoScaleAxis(v, orthoHandle_);
        const float out = orthoHandle_ == 0 ? d.x : -d.y; // towards the handle
        glm::vec3 size = orthoStartSize_;
        size[axis] = std::max(0.05f, snapTo(size[axis] + (axis == 1 ? out : 2.0f * out), step));
        if (std::abs(size[axis] - (*it)["size"][static_cast<std::size_t>(axis)].get<float>()) < 1e-4f) return true;
        record();
        (*it)["size"] = {round3(size.x), round3(size.y), round3(size.z)};
        changed();
        return true;
    }
    if (gizmo_ == Gizmo::Scale) { // an entity: uniform, either handle
        scaleEntityBy(orthoHandle_ == 0 ? d.x : -d.y, fine);
        return true;
    }
    // Move: along the handle's world axis (the centre: both of the view's), snapped on those only.
    glm::vec3 pos = orthoStartPos_;
    const auto along = [&](const glm::vec3& axis, float metres) {
        const int i = axisOf(axis);
        pos[i] = snapTo(orthoStartPos_[i] + axis[i] * metres, step);
    };
    if (orthoHandle_ != 1) along(v.u, d.x);
    if (orthoHandle_ != 0) along(v.v, d.y);
    if (!blockSel_) { // entities: the floor plane (their height follows the ground)
        moveTo({pos.x, pos.z});
        return true;
    }
    if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return true;
    record();
    (*it)["pos"] = {round3(pos.x), round3(pos.y), round3(pos.z)};
    changed();
    return true;
}

void Editor::drawOrthoGizmo(BLContext& c, const OrthoView& v, double mx, double my, double k) {
    const int mode = orthoGizmoMode(v);
    if (mode == -1) return;
    const glm::vec3 p = orthoAnchor();
    const double s = v.scale * k;
    const BLPoint a(mx + (glm::dot(p, v.u) - v.centre.x) * s, my + (glm::dot(p, v.v) - v.centre.y) * s);
    BLFont font;
    const bool text = uiFont(11.0f * static_cast<float>(k), font);
    if (mode == -2) { // Rotate: yaw only, turned in the Top view
        if (text) c.fillUtf8Text(BLPoint(a.x + 10 * k, a.y - 10 * k), font, "rotate in Top", SIZE_MAX, rgba(200, 200, 200, 110));
        return;
    }
    const int drag = orthoGizmoView_ == &v ? orthoHandle_ : -1;
    const auto look = [&](int handle, BLRgba32 color) { // white when hovered or dragged, thicker dragged
        c.setStrokeWidth((handle == drag ? 3.0 : 2.0) * k);
        return handle == drag || (drag < 0 && handle == v.hover) ? rgba(255, 255, 255) : color;
    };
    if (mode == static_cast<int>(Gizmo::Rotate)) {
        const BLRgba32 color = look(3, axisColor(1)); // about Y
        c.strokeCircle(a.x, a.y, kRingRadius * k, color);
        const json* it = item();
        const float yaw = glm::radians(it ? it->value("yaw", 0.0f) : 0.0f);
        // the block's local +x on the ring: world (cos, -sin) in X / Z = screen x / y
        c.fillCircle(a.x + std::cos(yaw) * kRingRadius * k, a.y - std::sin(yaw) * kRingRadius * k, 3.5 * k, color);
        if (drag == 3 && text) c.fillUtf8Text(BLPoint(a.x + (kRingRadius + 6) * k, a.y - (kRingRadius - 4) * k), font,
                                              std::format("{:.0f} deg", it ? it->value("yaw", 0.0f) : 0.0f).c_str(), SIZE_MAX, rgba(255, 255, 255, 220));
        c.setStrokeWidth(1.0);
        return;
    }
    const bool scale = mode == static_cast<int>(Gizmo::Scale);
    for (int handle = 0; handle < 2; ++handle) {
        const glm::vec3 axis = handle == 0 ? v.u : v.v;
        if (!scale && handle == 1 && !blockSel_ && axisOf(axis) == 1) continue; // entities never move in Y
        const BLRgba32 color = look(handle, axisColor(scale ? orthoScaleAxis(v, handle) : axisOf(axis)));
        const double dx = handle == 0 ? 1.0 : 0.0, dy = handle == 0 ? 0.0 : -1.0, nx = -dy, ny = dx;
        const double from = kCentre * k, to = kArrow * k;
        if (scale) { // a line out to a square
            const double tip = to - 5.0 * k;
            c.strokeLine(a.x + dx * from, a.y + dy * from, a.x + dx * tip, a.y + dy * tip, color);
            c.fillRect(BLRect(a.x + dx * to - 5.0 * k, a.y + dy * to - 5.0 * k, 10.0 * k, 10.0 * k), color);
        } else { // an arrow
            const double base = to - 11.0 * k, half = 5.0 * k;
            c.strokeLine(a.x + dx * from, a.y + dy * from, a.x + dx * base, a.y + dy * base, color);
            c.fillTriangle(a.x + dx * to, a.y + dy * to, a.x + dx * base + nx * half, a.y + dy * base + ny * half,
                           a.x + dx * base - nx * half, a.y + dy * base - ny * half, color);
        }
    }
    if (!scale) { // the centre square: free in the view's plane
        const BLRgba32 color = look(2, rgba(255, 205, 80));
        const BLRect r(a.x - kCentre * k, a.y - kCentre * k, 2.0 * kCentre * k, 2.0 * kCentre * k);
        c.fillRect(r, BLRgba32(color.r(), color.g(), color.b(), 70));
        c.strokeRect(r, color);
    }
    c.setStrokeWidth(1.0);
}

// The ortho views' camera mark moves only once the camera has fully stopped: no move and no turn
// for a moment (turning on the spot counts as moving, so mouse-look never redraws the views).
void Editor::trackCamera(float dt) {
    const dangine::Camera& cam = ctx_.player->camera();
    const glm::vec3 p = cam.position, f = cam.forward();
    if (glm::length(p - camLast_) > 0.002f || glm::length(f - camLastFwd_) > 0.001f) {
        camStill_ = 0.0f;
    } else if (camStill_ < 0.25f && (camStill_ += dt) >= 0.25f) { // just came to rest: once
        camRest_ = glm::round(p * 100.0f) / 100.0f;
        camRestFwd_ = glm::round(f * 20.0f) / 20.0f;
        camRestValid_ = true;
    }
    camLast_ = p;
    camLastFwd_ = f;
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
    if (const std::optional<SpawnPoint> s = playerStart()) { // the player start: green, with its facing
        const float yaw = glm::radians(s->yawDeg);
        const BLPoint a = px(s->position + glm::vec3(0.0f, 0.9f, 0.0f)), f = px(s->position + glm::vec3(-std::sin(yaw) * 1.2f, 0.9f, -std::cos(yaw) * 1.2f));
        c.setStrokeWidth(2.0 * k);
        c.strokeCircle(a.x, a.y, 6.0 * k, rgba(90, 240, 110, 230));
        c.strokeLine(a.x, a.y, f.x, f.y, rgba(90, 240, 110, 230));
        c.setStrokeWidth(1.0);
        if (text) c.fillUtf8Text(BLPoint(a.x + 8 * k, a.y + 14 * k), font, "player", SIZE_MAX, rgba(90, 240, 110, 200));
    }
    drawOrthoGizmo(c, v, mx, my, k);
    if (text) c.fillUtf8Text(BLPoint(6 * k, 14 * k), font, std::format("{}   {:.1f} px/m", v.name, v.scale).c_str(), SIZE_MAX, rgba(150, 200, 255, 230));
    v.canvas.end(*renderer_);
}
