// The 3D view's blockout tools: a block chip dragged from the panel into the view (it lands a set
// distance in front of the camera, under the cursor), and the gizmo on the selection: move
// (X / Y / Z arrows), rotate (the yaw ring) and scale (a block's own axes). Drawn on the Blend2D
// overlay (editor.cpp view3D); target pixels throughout, like the Panel maths.
#include "editor.h"

#include "editor_math.h"
#include "player.h"

#include <imgui.h>

#include <cmath>
#include <format>

namespace {

using json = nlohmann::ordered_json;

glm::vec3 worldAxis(int a) { return a == 0 ? glm::vec3(1, 0, 0) : a == 1 ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1); }

glm::vec3 vec3Of(const json& j) { return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()}; }

float round2(float v) { return std::round(v * 100.0f) / 100.0f; }

constexpr int kRing = 3;      // handle id of the rotate ring (0-2 are the axes)
constexpr int kRingSteps = 48;

} // namespace

glm::vec3 Editor::gizmoAnchor() {
    if (json* b = blockSel_ ? item() : nullptr) return vec3Of((*b)["pos"]) + glm::vec3(0.0f, (*b)["size"][1].get<float>() * 0.5f, 0.0f);
    return focus() + glm::vec3(0.0f, 0.5f, 0.0f);
}

// The handle's direction: world axes, except a block's scale handles follow its yaw.
glm::vec3 Editor::gizmoAxis(int a) {
    json* b = blockSel_ ? item() : nullptr;
    if (gizmo_ != Gizmo::Scale || !b || a == 1) return worldAxis(a);
    const float yaw = glm::radians(b->value("yaw", 0.0f)), c = std::cos(yaw), s = std::sin(yaw);
    return a == 0 ? glm::vec3(c, 0.0f, -s) : glm::vec3(s, 0.0f, c); // blockEdges' local x and z
}

bool Editor::gizmoShown() {
    if (!item() || (tool_ != Tool::Select && tool_ != Tool::Block)) return false;
    return gizmo_ != Gizmo::Scale || blockSel_; // only blocks scale
}

// Which handle is under the cursor (-1 none). `slack`: how near counts, in target pixels.
int Editor::gizmoPick(const Panel& p, glm::vec2 mouse, float slack) {
    if (!gizmoShown()) return -1;
    const glm::vec3 anchor = gizmoAnchor();
    const float len = std::max(0.4f, glm::distance(p.camera.position, anchor) * 0.16f);
    const auto a = projectTo(p, anchor);
    if (!a) return -1;
    if (gizmo_ == Gizmo::Rotate) {
        std::optional<glm::vec2> prev;
        for (int i = 0; i <= kRingSteps; ++i) {
            const float t = glm::two_pi<float>() * static_cast<float>(i) / kRingSteps;
            const auto q = projectTo(p, anchor + glm::vec3(std::cos(t), 0.0f, std::sin(t)) * len);
            if (q && prev && segmentDistance(mouse, *prev, *q) < slack) return kRing;
            prev = q;
        }
        return -1;
    }
    int best = -1;
    float bestD = slack;
    for (int axis = 0; axis < 3; ++axis) {
        if (axis == 1 && !blockSel_) continue; // entities stand on the ground
        const auto b = projectTo(p, anchor + gizmoAxis(axis) * len);
        if (!b) continue;
        const float d = segmentDistance(mouse, *a, *b);
        if (d < bestD) best = axis, bestD = d;
    }
    return best;
}

void Editor::gizmoBegin(const Panel& p, glm::vec2 mouse, int handle) {
    json* it = item();
    if (!it) return;
    gizmoDrag_ = handle;
    gizmoFrom_ = mouse;
    gizmoAnchor_ = gizmoAnchor();
    gizmoLen_ = std::max(0.4f, glm::distance(p.camera.position, gizmoAnchor_) * 0.16f);
    gizmoDir_ = handle < 3 ? gizmoAxis(handle) : glm::vec3(0.0f);
    gizmoStartYaw_ = it->value("yaw", 0.0f);
    if (blockSel_) {
        gizmoStartPos_ = vec3Of((*it)["pos"]);
        gizmoStartSize_ = vec3Of((*it)["size"]);
    } else {
        const glm::vec2 xz = entryPos(*it);
        gizmoStartPos_ = {xz.x, 0.0f, xz.y};
    }
    gizmoStartAngle_ = 0.0f;
    if (handle == kRing) { // where on the ring the drag started (the floor plane through the anchor)
        glm::vec3 o, d;
        rayAt(p, mouse, o, d);
        if (std::abs(d.y) > 1e-4f) {
            const glm::vec3 w = o + d * ((gizmoAnchor_.y - o.y) / d.y);
            gizmoStartAngle_ = std::atan2(w.z - gizmoAnchor_.z, w.x - gizmoAnchor_.x);
        }
    }
    dragRecorded_ = false;
}

void Editor::gizmoUpdate(const Panel& p, glm::vec2 mouse) {
    json* it = item();
    if (!it) {
        gizmoDrag_ = -1;
        return;
    }
    const auto record = [&] { // one undo step per drag
        if (!dragRecorded_) edit(false), dragRecorded_ = true;
    };
    const bool fine = ImGui::GetIO().KeyShift;
    if (gizmoDrag_ == kRing) { // yaw: the angle swept around the anchor on the floor plane
        glm::vec3 o, d;
        rayAt(p, mouse, o, d);
        if (std::abs(d.y) < 1e-4f) return;
        const float t = (gizmoAnchor_.y - o.y) / d.y;
        if (t < 0.0f) return;
        const glm::vec3 w = o + d * t;
        const float swept = glm::degrees(std::atan2(w.z - gizmoAnchor_.z, w.x - gizmoAnchor_.x) - gizmoStartAngle_);
        float yaw = snapTo(gizmoStartYaw_ - swept, fine ? 1.0f : 15.0f); // + yaw turns towards -X
        yaw = std::fmod(yaw + 540.0f, 360.0f) - 180.0f;
        if (std::abs(it->value("yaw", 0.0f) - yaw) < 1e-3f) return;
        record();
        (*it)["yaw"] = yaw;
        changed();
        return;
    }
    // Along a handle: the cursor's travel on the handle's screen direction, in metres.
    const auto a = projectTo(p, gizmoAnchor_), b = projectTo(p, gizmoAnchor_ + gizmoDir_ * gizmoLen_);
    if (!a || !b || glm::length(*b - *a) < 0.5f) return;
    const glm::vec2 dir = *b - *a;
    const float m = glm::dot(mouse - gizmoFrom_, dir) / glm::dot(dir, dir) * gizmoLen_;
    const float step = fine ? snap_ * 0.25f : snap_;
    if (gizmo_ == Gizmo::Scale && blockSel_) { // the base stays put: Y grows up, X / Z both ways
        glm::vec3 size = gizmoStartSize_;
        size[gizmoDrag_] = std::max(0.05f, snapTo(size[gizmoDrag_] + (gizmoDrag_ == 1 ? m : 2.0f * m), step));
        if (glm::all(glm::lessThan(glm::abs(size - vec3Of((*it)["size"])), glm::vec3(1e-4f)))) return;
        record();
        (*it)["size"] = {round2(size.x), round2(size.y), round2(size.z)};
        changed();
        return;
    }
    const glm::vec3 to = gizmoStartPos_ + gizmoDir_ * m;
    if (!blockSel_) { // entities: the floor plane (their height follows the ground)
        moveTo({snapTo(to.x, step), snapTo(to.z, step)});
        return;
    }
    const glm::vec3 pos(snapTo(to.x, step), snapTo(to.y, step), snapTo(to.z, step));
    if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return;
    record();
    (*it)["pos"] = {round2(pos.x), round2(pos.y), round2(pos.z)};
    changed();
}

void Editor::drawGizmo(BLContext& c, const Panel& p, const std::function<BLPoint(glm::vec2)>& px, double k) {
    if (!gizmoShown()) return;
    const glm::vec3 anchor = gizmoAnchor(); // where the selection is now (it follows a move)
    const float len = gizmoDrag_ >= 0 ? gizmoLen_ : std::max(0.4f, glm::distance(p.camera.position, anchor) * 0.16f);
    const auto a = projectTo(p, anchor);
    if (!a) return;
    const BLPoint o = px(*a);
    const int lit = gizmoDrag_ >= 0 ? gizmoDrag_ : gizmoHover_;
    const BLRgba32 axisColor[3] = {BLRgba32(255, 80, 64), BLRgba32(110, 220, 90), BLRgba32(80, 130, 255)};
    if (gizmo_ == Gizmo::Rotate) {
        BLPath ring;
        for (int i = 0; i <= kRingSteps; ++i) {
            const float t = glm::two_pi<float>() * static_cast<float>(i) / kRingSteps;
            const auto q = projectTo(p, anchor + glm::vec3(std::cos(t), 0.0f, std::sin(t)) * len);
            if (!q) continue;
            const BLPoint s = px(*q);
            if (ring.empty()) ring.moveTo(s);
            else ring.lineTo(s);
        }
        c.setStrokeWidth((lit == kRing ? 3.0 : 2.0) * k);
        c.strokePath(ring, lit == kRing ? BLRgba32(255, 255, 255) : BLRgba32(255, 205, 80));
        if (item()) { // where it faces now
            const float yaw = glm::radians(item()->value("yaw", 0.0f));
            if (const auto f = projectTo(p, anchor + glm::vec3(std::cos(yaw), 0.0f, -std::sin(yaw)) * len)) {
                const BLPoint e = px(*f);
                c.setStrokeWidth(1.5 * k);
                c.strokeLine(o.x, o.y, e.x, e.y, BLRgba32(255, 205, 80, 180));
            }
        }
        return;
    }
    for (int axis = 0; axis < 3; ++axis) {
        if (axis == 1 && !blockSel_) continue;
        const auto b = projectTo(p, anchor + (gizmoDrag_ == axis ? gizmoDir_ : gizmoAxis(axis)) * len);
        if (!b) continue;
        const BLPoint e = px(*b);
        const BLRgba32 col = lit == axis ? BLRgba32(255, 255, 255) : axisColor[axis];
        c.setStrokeWidth((lit == axis ? 3.5 : 2.5) * k);
        c.strokeLine(o.x, o.y, e.x, e.y, col);
        const double hs = 7.0 * k;
        if (gizmo_ == Gizmo::Scale) { // a square at the end
            c.fillRect(e.x - hs * 0.6, e.y - hs * 0.6, hs * 1.2, hs * 1.2, col);
            continue;
        }
        const glm::dvec2 d = glm::normalize(glm::dvec2(e.x - o.x, e.y - o.y) + glm::dvec2(1e-9)), side(-d.y, d.x);
        c.fillTriangle(e.x + d.x * hs, e.y + d.y * hs, e.x + side.x * hs * 0.5, e.y + side.y * hs * 0.5, e.x - side.x * hs * 0.5,
                       e.y - side.y * hs * 0.5, col);
    }
    c.fillCircle(o.x, o.y, 3.0 * k, BLRgba32(255, 255, 255, 220));
}

// Where a dragged block would land: `blockDistance_` along the ray under the cursor, snapped; the
// block's base is half its height below that point (so it sits around it).
glm::vec3 Editor::chipTarget(const Panel& p, glm::vec2 mouse) {
    glm::vec3 o, d;
    rayAt(p, mouse, o, d);
    const glm::vec3 at = o + d * blockDistance_;
    const glm::vec3 size = glm::max(blockSize_, glm::vec3(0.05f));
    glm::vec3 base(snapTo(at.x, snap_), snapTo(at.y - size.y * 0.5f, snap_), snapTo(at.z, snap_));
    // Never into the ground: on the floor (dungeons) or the terrain under it, if it would sink.
    const float ground = ctx_.terrain ? ctx_.terrain->heightAt(base.x, base.z) : 0.0f;
    base.y = std::max(base.y, std::round(ground * 100.0f) / 100.0f);
    return base;
}

// The chip's ghost: the block's outline where it would land.
void Editor::drawChipGhost(BLContext& c, const Panel& p, const std::function<BLPoint(glm::vec2)>& px, double k) {
    if (!chipDrag_ || !chipOverView_) return;
    json ghost = {{"shape", shape_ == 0 ? "box" : "ramp"}, {"pos", {chipBase_.x, chipBase_.y, chipBase_.z}},
                  {"size", {blockSize_.x, blockSize_.y, blockSize_.z}}, {"yaw", chipYaw_}};
    BLPath path;
    for (const auto& [a, b] : blockEdges(ghost)) {
        const auto s = projectTo(p, a), e = projectTo(p, b);
        if (s && e) path.moveTo(px(*s)), path.lineTo(px(*e));
    }
    c.setStrokeWidth(1.5 * k);
    c.strokePath(path, BLRgba32(90, 220, 230, 230));
}

// The Block tool's panel: what the next block is, the chip to drag, and the gizmo's mode.
void Editor::blockoutUi() {
    ImGui::SeparatorText("Blockout");
    ImGui::Combo("Shape", &shape_, "Box\0Ramp\0");
    ImGui::DragFloat3("Size", &blockSize_.x, 0.05f, 0.05f, 64.0f, "%.2f");
    static const char* kTex[] = {"blockout", "wall", "floor", "ceiling"};
    if (ImGui::BeginCombo("Texture", kTex[blockTex_])) {
        for (int i = 0; i < 4; ++i) {
            if (ImGui::Selectable(kTex[i], i == blockTex_)) blockTex_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::SliderFloat("Distance", &blockDistance_, 1.0f, 40.0f, "%.1f m");
    ImGui::Button(shape_ == 0 ? "Drag a box into the 3D view" : "Drag a ramp into the 3D view", ImVec2(-1.0f, 34.0f));
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) chipDrag_ = true;
    ImGui::TextDisabled("lands Distance ahead under the cursor; wheel while dragging changes it. Or click: on the floor");
}

void Editor::gizmoUi() {
    ImGui::SeparatorText("Gizmo");
    int mode = static_cast<int>(gizmo_);
    ImGui::RadioButton("Move", &mode, 0);
    ImGui::SameLine();
    ImGui::RadioButton("Rotate", &mode, 1);
    ImGui::SameLine();
    ImGui::RadioButton("Scale", &mode, 2);
    gizmo_ = static_cast<Gizmo>(mode);
    ImGui::TextDisabled("drag the handles in the 3D view (Shift: finer)");
}
