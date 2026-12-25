// The editor's ortho views, drawn with Blend2D: the level as thin lines from its data (walls,
// terrain contours and sections, blocks, entities, the camera), never a render of the game.
#include "editor.h"
#include <dangine/editor/area_view.h>

#include "components.h"
#include "editor_math.h"
#include <dangine/player.h>
#include "rigs.h"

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

// The views' colours, one set per editor theme (ed_theme): dark lines on white in light mode.
struct Ink {
    BLRgba32 background, gridMinor, gridMajor, gridAxes;
    BLRgba32 kinds[9]; // CadKind: Wall, WallVertical, Contour, ContourMajor, ProfileX, ProfileZ, TerrainOutline, Block, BlockVertical
    BLRgba32 chosen;   // the selection (block, entity ring, gizmo centre)
    BLRgba32 light, monster, pickup, entity, name;
    BLRgba32 camCross, camLabel, camMark, start, startLabel, viewLabel;
    BLRgba32 axis[3], hot, hint; // gizmo: per world axis, hovered / dragged, the "rotate in Top" hint
};

const Ink& ink() {
    static const Ink dark{
        rgba(16, 18, 24), rgba(255, 255, 255, 12), rgba(255, 255, 255, 34), rgba(70, 100, 170, 170),
        {rgba(205, 215, 235, 230), rgba(205, 215, 235, 120), rgba(110, 170, 120, 90), rgba(140, 205, 150, 190), rgba(110, 175, 125, 120),
         rgba(110, 175, 125, 120), rgba(160, 210, 165, 220), rgba(230, 150, 90, 220), rgba(230, 150, 90, 150)},
        rgba(255, 205, 80),
        rgba(255, 210, 90), rgba(255, 90, 80), rgba(90, 210, 255), rgba(120, 220, 140), rgba(200, 200, 200, 160),
        rgba(90, 220, 230, 110), rgba(90, 220, 230, 200), rgba(255, 255, 255, 210), rgba(90, 240, 110, 230), rgba(90, 240, 110, 200), rgba(150, 200, 255, 230),
        {rgba(235, 75, 70), rgba(95, 215, 90), rgba(80, 135, 255)}, rgba(255, 255, 255), rgba(200, 200, 200, 110),
    };
    static const Ink light{
        rgba(252, 252, 250), rgba(0, 0, 0, 14), rgba(0, 0, 0, 40), rgba(60, 100, 200, 170),
        {rgba(40, 48, 64, 230), rgba(40, 48, 64, 120), rgba(50, 120, 65, 110), rgba(35, 110, 50, 200), rgba(50, 125, 70, 140),
         rgba(50, 125, 70, 140), rgba(30, 100, 45, 230), rgba(205, 100, 30, 230), rgba(205, 100, 30, 160)},
        rgba(225, 150, 0),
        rgba(225, 160, 0), rgba(215, 50, 40), rgba(20, 140, 210), rgba(40, 160, 70), rgba(70, 70, 70, 190),
        rgba(0, 150, 165, 130), rgba(0, 130, 145, 220), rgba(20, 20, 20, 210), rgba(20, 170, 50, 230), rgba(20, 150, 45, 220), rgba(40, 90, 170, 230),
        {rgba(215, 50, 45), rgba(40, 165, 40), rgba(40, 100, 235)}, rgba(20, 20, 20), rgba(90, 90, 90, 150),
    };
    return editorTheme() == 1 ? light : dark;
}

BLRgba32 axisColor(int axis) { return ink().axis[std::clamp(axis, 0, 2)]; }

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

bool Editor::entityBox(dangine::Entity e, std::array<glm::vec3, 8>& corners) const {
    const dangine::Transform* t = ctx_.scene.registry.get<dangine::Transform>(e);
    if (!t) return false;
    glm::vec3 lo(1e30f), hi(-1e30f); // model space: scaled, before yaw
    const auto grow = [&](const glm::vec3& a, const glm::vec3& b) { lo = glm::min(lo, a), hi = glm::max(hi, b); };
    if (const dangine::ModelVisual* m = ctx_.scene.registry.get<dangine::ModelVisual>(e); m && m->model) {
        glm::vec3 a = m->model->obj.boundsMin * t->scale, b = m->model->obj.boundsMax * t->scale;
        if (m->spin != 0.0f) { // it turns: the circle it sweeps, as a square
            const float r = std::max({std::abs(a.x), std::abs(a.z), std::abs(b.x), std::abs(b.z)});
            a.x = a.z = -r, b.x = b.z = r;
        }
        grow(a + glm::vec3(0.0f, m->lift, 0.0f), b + glm::vec3(0.0f, m->lift, 0.0f));
    }
    if (const dangine::RigVisual* r = ctx_.scene.registry.get<dangine::RigVisual>(e); r && r->rig) grow(r->rig->rig.boundsMin * t->scale, r->rig->rig.boundsMax * t->scale);
    if (const dangine::SpriteVisual* s = ctx_.scene.registry.get<dangine::SpriteVisual>(e)) { // a billboard: as wide as it is deep
        const float half = s->size.x * 0.5f;
        grow({-half, s->lift, -half}, {half, s->lift + s->size.y, half});
    }
    if (lo.x > hi.x) { // no visual: the body, else the collider
        if (const dangine::Body* b = ctx_.scene.registry.get<dangine::Body>(e)) {
            const float half = b->settings.halfWidth;
            grow({-half, 0.0f, -half}, {half, b->settings.height, half});
        } else if (const dangine::Solid* s = ctx_.scene.registry.get<dangine::Solid>(e)) { // world aligned already
            for (int i = 0; i < 8; ++i) corners[static_cast<std::size_t>(i)] = {(i & 1) ? s->box.max.x : s->box.min.x, (i & 2) ? s->box.max.y : s->box.min.y,
                                                                               (i & 4) ? s->box.max.z : s->box.min.z};
            return true;
        } else {
            return false;
        }
    }
    const float yaw = glm::radians(t->yawDeg), c = std::cos(yaw), s = std::sin(yaw);
    for (int i = 0; i < 8; ++i) { // + yaw turns local +x towards -Z (as blocks and modelMatrix)
        const glm::vec3 p((i & 1) ? hi.x : lo.x, (i & 2) ? hi.y : lo.y, (i & 4) ? hi.z : lo.z);
        corners[static_cast<std::size_t>(i)] = t->position + glm::vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c);
    }
    return true;
}

// Blocks: the middle of the box; entities: the middle of theirs (or their dot).
glm::vec3 Editor::orthoAnchor() {
    if (json* b = blockSel_ ? item() : nullptr) return vec3Of((*b)["pos"]) + glm::vec3(0.0f, (*b)["size"][1].get<float>() * 0.5f, 0.0f);
    const dangine::Entity e = entityFor(selected_);
    if (std::array<glm::vec3, 8> box; e != dangine::kNoEntity && entityBox(e, box)) return (box[0] + box[7]) * 0.5f;
    if (const dangine::Transform* t = e == dangine::kNoEntity ? nullptr : ctx_.scene.registry.get<dangine::Transform>(e)) return t->position + glm::vec3(0.0f, 0.4f, 0.0f);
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
        if (dangine::Transform* t = blockSel_ ? nullptr : ctx_.scene.registry.get<dangine::Transform>(entityFor(selected_))) t->yawDeg = yaw;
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
    const bool text = dangine::uiFont(11.0f * static_cast<float>(k), font);
    if (mode == -2) { // Rotate: yaw only, turned in the Top view
        if (text) c.fillUtf8Text(BLPoint(a.x + 10 * k, a.y - 10 * k), font, "rotate in Top", SIZE_MAX, ink().hint);
        return;
    }
    const int drag = orthoGizmoView_ == &v ? orthoHandle_ : -1;
    const auto look = [&](int handle, BLRgba32 color) { // white when hovered or dragged, thicker dragged
        c.setStrokeWidth((handle == drag ? 3.0 : 2.0) * k);
        return handle == drag || (drag < 0 && handle == v.hover) ? ink().hot : color;
    };
    if (mode == static_cast<int>(Gizmo::Rotate)) {
        const BLRgba32 color = look(3, axisColor(1)); // about Y
        c.strokeCircle(a.x, a.y, kRingRadius * k, color);
        const json* it = item();
        const float yaw = glm::radians(it ? it->value("yaw", 0.0f) : 0.0f);
        // the block's local +x on the ring: world (cos, -sin) in X / Z = screen x / y
        c.fillCircle(a.x + std::cos(yaw) * kRingRadius * k, a.y - std::sin(yaw) * kRingRadius * k, 3.5 * k, color);
        if (drag == 3 && text) c.fillUtf8Text(BLPoint(a.x + (kRingRadius + 6) * k, a.y - (kRingRadius - 4) * k), font,
                                              std::format("{:.0f} deg", it ? it->value("yaw", 0.0f) : 0.0f).c_str(), SIZE_MAX, ink().hot);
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
        const BLRgba32 color = look(2, ink().chosen);
        const BLRect r(a.x - kCentre * k, a.y - kCentre * k, 2.0 * kCentre * k, 2.0 * kCentre * k);
        c.fillRect(r, BLRgba32(color.r(), color.g(), color.b(), 70));
        c.strokeRect(r, color);
    }
    c.setStrokeWidth(1.0);
}

// The ortho views' camera mark moves only once the camera has fully stopped: no move and no turn
// for a moment (turning on the spot counts as moving, so mouse-look never redraws the views).
void Editor::trackCamera(float dt) {
    const dangine::Camera& cam = ctx_.scene.player->camera();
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
    geometry_ = dangine::gridOutlines(ctx_.scene.world.map);
    if (ctx_.scene.world.terrain) {
        const dangine::Heightfield& hf = *ctx_.scene.world.terrain;
        float lo = 1e9f, hi = -1e9f;
        for (const float h : hf.heights) lo = std::min(lo, h), hi = std::max(hi, h);
        // About 12 contour levels over the terrain's range, at a round interval.
        float interval = 0.25f;
        while ((hi - lo) / interval > 12.0f) interval *= 2.0f;
        for (auto&& part : {dangine::terrainContours(hf, interval), dangine::terrainProfiles(hf, 4), dangine::terrainOutline(hf)}) {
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
    const Ink& in = ink();
    c.fillAll(in.background);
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
        c.strokePath(minor, in.gridMinor);
        c.strokePath(major, in.gridMajor);
        c.strokePath(axes, in.gridAxes);
    }
    { // walls and terrain, one path per kind of line
        ensureGeometry();
        const dangine::CadView view = std::abs(v.v.y) < 0.5f ? dangine::CadView::Top : std::abs(v.u.x) > 0.5f ? dangine::CadView::Front : dangine::CadView::Side;
        constexpr int kKinds = 9;
        BLPath paths[kKinds];
        for (const dangine::CadSegment& seg : geometry_) {
            if (seg.kind >= kKinds || !dangine::cadShowIn(static_cast<dangine::CadKind>(seg.kind), view)) continue;
            paths[seg.kind].moveTo(px(seg.a));
            paths[seg.kind].lineTo(px(seg.b));
        }
        for (int i = 0; i < kKinds; ++i) {
            if (!paths[i].empty()) c.strokePath(paths[i], in.kinds[i]);
        }
    }
    if (dangine::areasShown(true)) paintAreas(c, v, px, k); // View > Areas
    { // blocks, from the document (they change as you drag them); the selected one gold
        BLPath normal, chosen;
        int i = 0;
        for (const json& b : doc_.value("blocks", json::array())) {
            BLPath& path = blockSel_ && selected_ == i++ ? chosen : normal;
            for (const auto& [a, e] : blockEdges(b)) path.moveTo(px(a)), path.lineTo(px(e));
        }
        c.strokePath(normal, in.kinds[7]);
        c.setStrokeWidth(1.6 * k);
        c.strokePath(chosen, in.chosen);
        c.setStrokeWidth(1.0);
    }
    BLFont font;
    const bool text = dangine::uiFont(11.0f * k, font);
    // Entities, at their size: the box's footprint (Top) or side (Front / Side) filled in the colour
    // of what they are, or a dot as wide as the box when that is too small to read (3 px at least).
    // Biggest first, so small things stay on top; named when zoomed in; the selected one in gold.
    struct Mark {
        dangine::Entity e;
        int index;
        BLPoint shape[4]; // n == 0: a dot
        int n = 0;
        BLPoint lo, hi; // screen extent
        double area = 0.0;
    };
    std::vector<Mark> marks;
    const auto pf = [&](const glm::vec3& p) { return BLPoint(mx + (glm::dot(p, v.u) - v.centre.x) * s, my + (glm::dot(p, v.v) - v.centre.y) * s); };
    const bool top = isTop(v.v);
    const double minDot = 3.0 * k, minShape = 7.0 * k;
    ctx_.scene.registry.each<dangine::LevelRef, dangine::Transform>([&](dangine::Entity e, dangine::LevelRef& ref, dangine::Transform& tr) {
        Mark m{e, ref.index};
        std::array<glm::vec3, 8> box;
        if (entityBox(e, box)) {
            m.lo = BLPoint(1e30, 1e30), m.hi = BLPoint(-1e30, -1e30);
            for (const glm::vec3& corner : box) {
                const BLPoint q = pf(corner);
                m.lo = BLPoint(std::min(m.lo.x, q.x), std::min(m.lo.y, q.y)), m.hi = BLPoint(std::max(m.hi.x, q.x), std::max(m.hi.y, q.y));
            }
        } else {
            m.lo = m.hi = pf(tr.position + glm::vec3(0.0f, 0.4f, 0.0f));
        }
        const double wide = m.hi.x - m.lo.x, tall = m.hi.y - m.lo.y;
        m.area = wide * tall;
        if (std::max(wide, tall) >= minShape) {
            m.n = 4;
            if (top) { // the footprint, turned with the entity: corners (x, z) lo-lo, hi-lo, hi-hi, lo-hi
                for (int i = 0; i < 4; ++i) m.shape[i] = pf(box[static_cast<std::size_t>(std::array{0, 1, 5, 4}[static_cast<std::size_t>(i)])]);
            } else {
                m.shape[0] = m.lo, m.shape[1] = BLPoint(m.hi.x, m.lo.y), m.shape[2] = m.hi, m.shape[3] = BLPoint(m.lo.x, m.hi.y);
            }
        } else { // a dot covering the box
            const BLPoint mid((m.lo.x + m.hi.x) * 0.5, (m.lo.y + m.hi.y) * 0.5);
            const double r = std::max(minDot, std::max(wide, tall) * 0.5);
            m.lo = BLPoint(mid.x - r, mid.y - r), m.hi = BLPoint(mid.x + r, mid.y + r);
        }
        marks.push_back(m);
    });
    std::sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.area > b.area; });
    for (const Mark& m : marks) {
        const bool sel = !blockSel_ && selected_ == m.index;
        const BLRgba32 color = ctx_.scene.registry.get<dangine::LightSource>(m.e) ? in.light : ctx_.scene.registry.get<Brain>(m.e) ? in.monster
                             : ctx_.scene.registry.get<Pickup>(m.e) ? in.pickup : in.entity;
        if (m.n == 0) {
            const double r = (m.hi.x - m.lo.x) * 0.5, cx = m.lo.x + r, cy = m.lo.y + r;
            c.fillCircle(cx, cy, sel ? r + 1.5 * k : r, color);
            if (sel) {
                c.setStrokeWidth(1.5 * k);
                c.strokeCircle(cx, cy, r + 5.0 * k, in.chosen);
            }
        } else {
            BLPath shape;
            shape.moveTo(m.shape[0]);
            for (int i = 1; i < 4; ++i) shape.lineTo(m.shape[i]);
            shape.close();
            c.fillPath(shape, BLRgba32(color.r(), color.g(), color.b(), sel ? 110u : 70u));
            c.setStrokeWidth((sel ? 2.0 : 1.2) * k);
            c.strokePath(shape, sel ? in.chosen : color);
        }
        c.setStrokeWidth(1.0);
        const dangine::Name* name = ctx_.scene.registry.get<dangine::Name>(m.e);
        if (text && name && v.scale > 28.0f) c.fillUtf8Text(BLPoint(m.hi.x + 4 * k, m.lo.y + 9 * k), font, name->kind.c_str(), SIZE_MAX, in.name);
    }
    { // the camera: a crosshair through where it came to rest (a 3D reference across the views)
        // and the live camera with the way it looks
        if (camRestValid_) {
            const BLPoint r = px(camRest_);
            BLPath cross;
            cross.moveTo(r.x, 0), cross.lineTo(r.x, h);
            cross.moveTo(0, r.y), cross.lineTo(w, r.y);
            c.strokePath(cross, in.camCross);
            if (text) {
                const std::string label = std::format("{:.2f}, {:.2f}, {:.2f}", camRest_.x, camRest_.y, camRest_.z);
                c.fillUtf8Text(BLPoint(r.x + 5 * k, r.y - 5 * k), font, label.c_str(), SIZE_MAX, in.camLabel);
            }
        }
        // (at rest: the views redraw when the camera stops, not while it flies)
        const BLPoint a = px(camRest_), f = px(camRest_ + camRestFwd_ * 1.5f);
        c.strokeCircle(a.x, a.y, 4.0 * k, in.camMark);
        c.strokeLine(a.x, a.y, f.x, f.y, in.camMark);
    }
    if (const std::optional<dangine::SpawnPoint> s = playerStart()) { // the player start: green, with its facing
        const float yaw = glm::radians(s->yawDeg);
        const BLPoint a = px(s->position + glm::vec3(0.0f, 0.9f, 0.0f)), f = px(s->position + glm::vec3(-std::sin(yaw) * 1.2f, 0.9f, -std::cos(yaw) * 1.2f));
        c.setStrokeWidth(2.0 * k);
        c.strokeCircle(a.x, a.y, 6.0 * k, in.start);
        c.strokeLine(a.x, a.y, f.x, f.y, in.start);
        c.setStrokeWidth(1.0);
        if (text) c.fillUtf8Text(BLPoint(a.x + 8 * k, a.y + 14 * k), font, "player", SIZE_MAX, in.startLabel);
    }
    drawOrthoGizmo(c, v, mx, my, k);
    if (text) c.fillUtf8Text(BLPoint(6 * k, 14 * k), font, std::format("{}   {:.1f} px/m", v.name, v.scale).c_str(), SIZE_MAX, in.viewLabel);
    v.canvas.end(*renderer_);
}
