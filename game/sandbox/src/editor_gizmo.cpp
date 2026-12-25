// The 3D view's blockout tools: a block chip dragged from the panel into the view (it lands a set
// distance in front of the camera, under the cursor), and the gizmo on the selection: move
// (X / Y / Z arrows), rotate (the yaw ring) and scale (a block's own axes). The gizmo is real
// geometry (gizmo3d meshes) drawn by the renderer's full-resolution overlay pass, on top of the
// world; it is picked and dragged with rays, from the studio's cursor or the in-game crosshair.
#include "editor.h"

#include "editor_math.h"
#include <dangine/editor/gizmo3d.h>
#include <dangine/player.h>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <cmath>
#include <format>

namespace {

using json = nlohmann::ordered_json;

glm::vec3 worldAxis(int a) { return a == 0 ? glm::vec3(1, 0, 0) : a == 1 ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1); }

glm::vec3 vec3Of(const json& j) { return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()}; }

float round2(float v) { return std::round(v * 100.0f) / 100.0f; }

constexpr int kRing = dangine::gizmo3d::kRing;
constexpr int kPlane = dangine::gizmo3d::kPlane; // kPlane + n: the move square whose normal is axis n
constexpr float kPickRadius = 0.12f;     // how near a ray counts, as a part of the handle length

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

glm::vec4 Editor::selectionPos() {
    const json* it = item();
    if (!it) return glm::vec4(0.0f);
    const glm::vec2 xz = entryPos(*it);
    const float y = blockSel_ ? (*it)["pos"][1].get<float>() : it->value("lift", 0.0f);
    return {xz.x, y, xz.y, it->value("yaw", 0.0f)};
}

bool Editor::gizmoShown() { return item() && (tool_ == Tool::Select || tool_ == Tool::Block); }

bool Editor::gizmoAxisOn(int a) {
    if (gizmo_ == Gizmo::Scale && !blockSel_) return a == 1; // entities: one handle, uniform scale
    return a != 1 || blockSel_ || gizmoFull_;                // entities stand on the ground, unless lifted with the full gizmo
}

// Gimbal rings, in the order the angles apply (yaw, then pitch about the turned x, then roll
// about the turned and tilted z): dragging one changes exactly its own angle.
glm::vec3 Editor::gizmoRingAxis(int ring) {
    const json* it = item();
    const float yaw = glm::radians(it ? it->value("yaw", 0.0f) : 0.0f), pitch = glm::radians(it ? it->value("pitch", 0.0f) : 0.0f);
    if (ring == 1) return {0.0f, 1.0f, 0.0f};
    if (ring == 0) return {std::cos(yaw), 0.0f, -std::sin(yaw)};
    return {std::cos(pitch) * std::sin(yaw), -std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
}

// An entity's height above the ground: the level's "lift", and its transform now.
void Editor::setLift(float lift) {
    json* it = blockSel_ ? nullptr : item();
    if (!it) return;
    lift = round2(lift);
    const float was = it->value("lift", 0.0f);
    if (std::abs(lift - was) < 1e-4f) return;
    if (!dragRecorded_) edit(false), dragRecorded_ = true;
    if (std::abs(lift) < 1e-4f) it->erase("lift");
    else (*it)["lift"] = lift;
    if (dangine::Transform* t = ctx_.scene.registry.get<dangine::Transform>(entityFor(selected_))) t->position.y += lift - was; // on screen now
    changed();
}

// An entity's uniform scale from the drag (1 m out doubles it); one undo step per drag.
void Editor::scaleEntityBy(float metres, bool fine) {
    json* it = blockSel_ ? nullptr : item();
    if (!it) return;
    const float s = std::max(0.1f, snapTo(scaleStart_ * (1.0f + metres), fine ? 0.01f : 0.05f));
    const float was = it->value("scale", 1.0f);
    if (std::abs(s - was) < 1e-4f) return;
    if (!dragRecorded_) edit(false), dragRecorded_ = true;
    if (std::abs(s - 1.0f) < 1e-4f) it->erase("scale");
    else (*it)["scale"] = round2(s);
    if (dangine::Transform* t = ctx_.scene.registry.get<dangine::Transform>(entityFor(selected_))) t->scale *= s / was; // on screen now
    changed();
}

// The same size on screen at any distance; fixed while a drag lasts (it would creep otherwise).
float Editor::gizmoLength(const dangine::Camera& cam) {
    if (gizmoDrag_ >= 0) return gizmoLen_;
    static const dangine::CVar* size = dangine::cvars().find("ed_gizmo_size"); // a part of the view's height
    const float fraction = std::clamp(size ? size->asFloat() : 0.14f, 0.03f, 0.5f);
    return std::max(0.1f, dangine::gizmo3d::screenConstantLength(cam.position, gizmoAnchor(), cam.fovY, fraction));
}

int Editor::gizmoPick(const glm::vec3& origin, const glm::vec3& dir) {
    if (!gizmoShown()) return -1;
    dangine::gizmo3d::Handles h;
    h.origin = gizmoAnchor();
    h.length = gizmoLength(ctx_.scene.player->camera());
    h.mode = static_cast<dangine::gizmo3d::Mode>(gizmo_);
    for (int a = 0; a < 3; ++a) h.axes[a] = gizmoAxis(a);
    for (int a = 0; a < 3; ++a) h.axisOn[a] = gizmoAxisOn(a);
    for (int i = 0; i < 3; ++i) h.ringAxes[i] = gizmoRingAxis(i), h.ringOn[i] = gizmoRingOn(i);
    return dangine::gizmo3d::pick(h, origin, dir, kPickRadius * h.length);
}

void Editor::gizmoBegin(const glm::vec3& origin, const glm::vec3& dir, int handle) {
    json* it = item();
    if (!it) return;
    gizmoLen_ = gizmoLength(ctx_.scene.player->camera());
    gizmoDrag_ = handle;
    gizmoAnchor_ = gizmoAnchor();
    const int ring = dangine::gizmo3d::ringIndex(handle);
    gizmoDir_ = handle < 3 ? gizmoAxis(handle) : ring >= 0 ? gizmoRingAxis(ring) : gizmoAxis(handle - kPlane); // a plane: its normal; a ring: its axis
    gizmoStartYaw_ = it->value("yaw", 0.0f);
    gizmoStartPitch_ = it->value("pitch", 0.0f);
    gizmoStartRoll_ = it->value("roll", 0.0f);
    scaleStart_ = it->value("scale", 1.0f);
    if (blockSel_) {
        gizmoStartPos_ = vec3Of((*it)["pos"]);
        gizmoStartSize_ = vec3Of((*it)["size"]);
    } else {
        const glm::vec2 xz = entryPos(*it);
        gizmoStartPos_ = {xz.x, it->value("lift", 0.0f), xz.y};
    }
    const std::optional<float> at = ring >= 0 ? dangine::gizmo3d::ringAngleAbout(gizmoAnchor_, gizmoDir_, origin, dir)
                                              : dangine::gizmo3d::axisParam(gizmoAnchor_, gizmoDir_, origin, dir);
    gizmoStartParam_ = gizmoLastParam_ = at.value_or(0.0f);
    if (handle >= kPlane) gizmoStartHit_ = gizmoLastHit_ = dangine::gizmo3d::planeHit(gizmoAnchor_, gizmoDir_, origin, dir).value_or(gizmoAnchor_);
    dragRecorded_ = false;
}

void Editor::gizmoUpdate(const glm::vec3& origin, const glm::vec3& dir) {
    json* it = item();
    if (!it) {
        gizmoDrag_ = -1;
        return;
    }
    const auto record = [&] { // one undo step per drag
        if (!dragRecorded_) edit(false), dragRecorded_ = true;
    };
    const bool fine = ImGui::GetIO().KeyShift;
    if (const int ring = dangine::gizmo3d::ringIndex(gizmoDrag_); ring >= 0) { // the angle swept about the ring's axis (right-handed, as glm::rotate)
        if (const std::optional<float> a = dangine::gizmo3d::ringAngleAbout(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastParam_ = *a;
        const float swept = std::remainder(gizmoLastParam_ - gizmoStartParam_, glm::two_pi<float>());
        const char* key = ring == 1 ? "yaw" : ring == 0 ? "pitch" : "roll";
        const float start = ring == 1 ? gizmoStartYaw_ : ring == 0 ? gizmoStartPitch_ : gizmoStartRoll_;
        float angle = snapTo(start + glm::degrees(swept), fine ? 1.0f : 15.0f);
        angle = std::fmod(angle + 540.0f, 360.0f) - 180.0f;
        if (std::abs(it->value(key, 0.0f) - angle) < 1e-3f) return;
        record();
        if (ring != 1 && std::abs(angle) < 1e-3f) it->erase(key); // level files keep only real tilts
        else (*it)[key] = angle;
        if (dangine::Transform* t = blockSel_ ? nullptr : ctx_.scene.registry.get<dangine::Transform>(entityFor(selected_))) // on screen now
            (ring == 1 ? t->yawDeg : ring == 0 ? t->pitchDeg : t->rollDeg) = angle;
        changed();
        return;
    }
    if (gizmoDrag_ >= kPlane) { // across a plane: the ray's hit on it, moved from the grab (the other axis stays)
        if (const std::optional<glm::vec3> p = dangine::gizmo3d::planeHit(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastHit_ = *p;
        glm::vec3 delta = gizmoLastHit_ - gizmoStartHit_;
        if (glm::length(delta) > 200.0f) delta *= 200.0f / glm::length(delta); // a grazing ray: not off to the horizon
        const glm::vec3 to = gizmoStartPos_ + delta;
        const float step = fine ? snap_ * 0.25f : snap_;
        const int n = gizmoDrag_ - kPlane;
        glm::vec3 pos(snapTo(to.x, step), snapTo(to.y, step), snapTo(to.z, step));
        pos[n] = gizmoStartPos_[n]; // exactly where it was across the plane (no snapping drift)
        if (!blockSel_) {
            moveTo({pos.x, pos.z});
            setLift(pos.y);
            return;
        }
        if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return;
        record();
        (*it)["pos"] = {round2(pos.x), round2(pos.y), round2(pos.z)};
        changed();
        return;
    }
    // Along a handle: where the ray passes closest to its line, in metres from the grab.
    if (const std::optional<float> t = dangine::gizmo3d::axisParam(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastParam_ = *t;
    const float m = std::clamp(gizmoLastParam_ - gizmoStartParam_, -200.0f, 200.0f);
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
    if (gizmo_ == Gizmo::Scale) { // an entity: uniform
        scaleEntityBy(m, fine);
        return;
    }
    const glm::vec3 to = gizmoStartPos_ + gizmoDir_ * m;
    if (!blockSel_) { // entities: the floor plane (their height follows the ground), or up / down (the full gizmo's lift)
        if (gizmoDrag_ == 1) setLift(snapTo(to.y, step));
        else moveTo({snapTo(to.x, step), snapTo(to.z, step)});
        return;
    }
    const glm::vec3 pos(snapTo(to.x, step), snapTo(to.y, step), snapTo(to.z, step));
    if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return;
    record();
    (*it)["pos"] = {round2(pos.x), round2(pos.y), round2(pos.z)};
    changed();
}

void Editor::drawGizmo(dangine::Renderer& r) {
    if (!gizmoMeshes_[0]) {
        gizmoMeshes_[0] = r.createMesh(dangine::gizmo3d::arrowMesh());
        gizmoMeshes_[1] = r.createMesh(dangine::gizmo3d::scaleHandleMesh());
        gizmoMeshes_[2] = r.createMesh(dangine::gizmo3d::ringMesh());
        gizmoMeshes_[3] = r.createMesh(dangine::gizmo3d::cubeMesh());
    }
    if (!gizmoShown()) return;
    const glm::vec3 o = gizmoAnchor(); // where the selection is now (it follows a move)
    const float len = gizmoLength(ctx_.scene.player->camera());
    const int lit = gizmoDrag_ >= 0 ? gizmoDrag_ : gizmoHover_;
    const glm::vec4 hot(1.0f, 0.96f, 0.55f, 1.0f);
    const glm::vec4 axisColor[3] = {{0.92f, 0.30f, 0.25f, 1.0f}, {0.42f, 0.86f, 0.35f, 1.0f}, {0.32f, 0.52f, 1.0f, 1.0f}};
    if (gizmo_ == Gizmo::Rotate) {
        const glm::vec4 ringColor[3] = {axisColor[0], glm::vec4(1.0f, 0.8f, 0.3f, 1.0f), axisColor[2]}; // pitch red, yaw amber, roll blue
        for (int i = 0; i < 3; ++i) {
            if (!gizmoRingOn(i)) continue;
            const glm::vec3 axis = dangine::gizmo3d::ringIndex(gizmoDrag_) == i ? gizmoDir_ : gizmoRingAxis(i);
            r.drawOverlayMesh(gizmoMeshes_[2], dangine::gizmo3d::axisTransform(o, axis, len), // the radius they are picked at
                              lit == dangine::gizmo3d::ringHandle(i) ? hot : ringColor[i]);
        }
        const float yaw = glm::radians(item()->value("yaw", 0.0f)); // where it faces now: local +x
        r.drawOverlayMesh(gizmoMeshes_[0], dangine::gizmo3d::axisTransform(o, {std::cos(yaw), 0.0f, -std::sin(yaw)}, len * 0.85f),
                          glm::vec4(1.0f, 0.8f, 0.3f, 0.6f));
    } else {
        const dangine::MeshHandle handle = gizmo_ == Gizmo::Scale ? gizmoMeshes_[1] : gizmoMeshes_[0];
        for (int a = 0; a < 3; ++a) {
            if (!gizmoAxisOn(a)) continue;
            const glm::vec3 axis = gizmoDrag_ == a ? gizmoDir_ : gizmoAxis(a);
            r.drawOverlayMesh(handle, dangine::gizmo3d::axisTransform(o, axis, len), lit == a ? hot : axisColor[a]);
        }
        if (gizmo_ == Gizmo::Move) { // the squares between two arrows: drag across that plane
            dangine::gizmo3d::Handles h;
            h.origin = o;
            h.length = len;
            for (int a = 0; a < 3; ++a) h.axes[a] = gizmoAxis(a);
            for (int n = 0; n < 3; ++n) {
                int a = 0, b = 0;
                dangine::gizmo3d::planeAxes(n, a, b);
                if (!gizmoAxisOn(a) || !gizmoAxisOn(b)) continue;
                const glm::vec4 c = lit == kPlane + n ? glm::vec4(hot.r, hot.g, hot.b, 0.85f) : glm::vec4(glm::vec3(axisColor[n]), 0.55f);
                r.drawOverlayMesh(gizmoMeshes_[3], dangine::gizmo3d::planeTransform(h, n), c);
            }
        }
    }
    r.drawOverlayMesh(gizmoMeshes_[3], glm::scale(glm::translate(glm::mat4(1.0f), o), glm::vec3(0.1f * len)), glm::vec4(1.0f));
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
    const float ground = ctx_.scene.world.terrain ? ctx_.scene.world.terrain->heightAt(base.x, base.z) : 0.0f;
    base.y = std::max(base.y, std::round(ground * 100.0f) / 100.0f);
    return base;
}

// The player start: a green post with an arrow the way the player will face.
void Editor::drawPlayerStart(dangine::Renderer& r) {
    const std::optional<dangine::SpawnPoint> s = playerStart();
    if (!s || !gizmoMeshes_[0]) return;
    const glm::vec3 eye = ctx_.scene.player->camera().position; // standing on it: it would fill the view
    if (glm::length(glm::vec2(eye.x - s->position.x, eye.z - s->position.z)) < 1.0f) return;
    const glm::vec4 green(0.35f, 0.95f, 0.45f, 0.85f);
    r.drawOverlayMesh(gizmoMeshes_[3], glm::scale(glm::translate(glm::mat4(1.0f), s->position + glm::vec3(0.0f, 0.9f, 0.0f)), glm::vec3(0.12f, 1.8f, 0.12f)), green);
    const float yaw = glm::radians(s->yawDeg); // facing: forward is (-sin, -cos) in X / Z
    r.drawOverlayMesh(gizmoMeshes_[0], dangine::gizmo3d::axisTransform(s->position + glm::vec3(0.0f, 1.6f, 0.0f), {-std::sin(yaw), 0.0f, -std::cos(yaw)}, 0.8f), green);
}

// The chip's ghost: a translucent box where the block would land.
void Editor::drawChipGhost(dangine::Renderer& r) {
    if (!chipDrag_ || !chipOverView_ || !gizmoMeshes_[3]) return;
    const glm::vec3 size = glm::max(blockSize_, glm::vec3(0.05f));
    glm::mat4 m = glm::translate(glm::mat4(1.0f), chipBase_ + glm::vec3(0.0f, size.y * 0.5f, 0.0f));
    m = glm::rotate(m, glm::radians(chipYaw_), glm::vec3(0.0f, 1.0f, 0.0f)); // + yaw: local +x towards -Z
    r.drawOverlayMesh(gizmoMeshes_[3], glm::scale(m, size), glm::vec4(0.35f, 0.86f, 0.9f, 0.4f));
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
