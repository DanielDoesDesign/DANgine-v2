// The 3D view's blockout tools: a block chip dragged from the panel into the view (it lands a set
// distance in front of the camera, under the cursor), and the gizmo on the selection: move
// (X / Y / Z arrows), rotate (the yaw ring) and scale (a block's own axes). The gizmo is real
// geometry (gizmo3d meshes) drawn by the renderer's full-resolution overlay pass, on top of the
// world; it is picked and dragged with rays, from the studio's cursor or the in-game crosshair.
#include <dangine/editor/editor.h>
#include <dangine/editor/overlay.h>

#include <dangine/editor/editor_math.h>
#include <dangine/editor/gizmo3d.h>
#include <dangine/level_pos.h>
#include <dangine/player.h>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <cmath>
#include <format>

namespace dangine {

namespace {

using json = nlohmann::ordered_json;

glm::vec3 worldAxis(int a) { return a == 0 ? glm::vec3(1, 0, 0) : a == 1 ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1); }

glm::vec3 vec3Of(const json& j) { return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()}; }

float round2(float v) { return std::round(v * 100.0f) / 100.0f; }

constexpr int kPlane = gizmo3d::kPlane; // kPlane + n: the move square whose normal is axis n
constexpr float kPickRadius = 0.12f;     // how near a ray counts, as a part of the handle length

} // namespace

glm::vec3 Editor::gizmoAnchor() {
    if (json* b = blockSel_ ? item() : nullptr) return vec3Of((*b)["pos"]) + glm::vec3(0.0f, (*b)["size"][1].get<float>() * 0.5f, 0.0f);
    return focus() + glm::vec3(0.0f, 0.5f, 0.0f);
}

// The handle's direction: world axes, except the scale handles follow the selection's yaw (its own x and z).
glm::vec3 Editor::gizmoAxis(int a) {
    json* it = item();
    if (gizmo_ != Gizmo::Scale || !it || a == 1) return worldAxis(a);
    const float yaw = glm::radians(it->value("yaw", 0.0f)), c = std::cos(yaw), s = std::sin(yaw);
    return a == 0 ? glm::vec3(c, 0.0f, -s) : glm::vec3(s, 0.0f, c); // blockEdges' (and a Transform's) local x and z
}

glm::vec4 Editor::selectionPos() {
    const json* it = item();
    if (!it) return glm::vec4(0.0f);
    const glm::vec2 xz = entryPos(*it);
    const float y = blockSel_ ? (*it)["pos"][1].get<float>() : entryHeight(selected_);
    return {xz.x, y, xz.y, it->value("yaw", 0.0f)};
}

bool Editor::gizmoShown() { return item() && (tool_ == Tool::Select || tool_ == Tool::Block); }

bool Editor::gizmoAxisOn(int) { return true; } // X, Y and Z for everything: things go anywhere in space (level_pos.h)

// Gimbal rings, in the order the angles apply (yaw, then pitch about the turned x, then roll
// about the turned and tilted z): dragging one changes exactly its own angle.
glm::vec3 Editor::gizmoRingAxis(int ring) {
    const json* it = item();
    const float yaw = glm::radians(it ? it->value("yaw", 0.0f) : 0.0f), pitch = glm::radians(it ? it->value("pitch", 0.0f) : 0.0f);
    if (ring == 1) return {0.0f, 1.0f, 0.0f};
    if (ring == 0) return {std::cos(yaw), 0.0f, -std::sin(yaw)};
    return {std::cos(pitch) * std::sin(yaw), -std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
}

// An entity's world y: its "pos" y (local to a parent; level_pos.h), and its transform now.

// The floor below `top` at `xz`: rays straight down that pass through the entity's own colliders (a
// building's boxes) and stop on the first other surface (the terrain, a tile, a block, a storey); a
// dungeon's storey floor or the terrain when nothing is hit (the start was underground).
float Editor::groundUnder(EntityId e, glm::vec2 xz, float top) const {
    AABB own{glm::vec3(1e9f), glm::vec3(-1e9f)};
    if (std::array<glm::vec3, 8> box; e != kNoEntity && entityBox(e, box))
        for (const glm::vec3& c : box) own.min = glm::min(own.min, c), own.max = glm::max(own.max, c);
    const auto mine = [&](std::uint32_t id) {
        if (id == 0) return false; // the terrain
        for (const ColliderInfo& c : scene_->world.collision.colliders())
            if (c.id == id) return glm::all(glm::greaterThanEqual(c.bounds.min, own.min - 0.05f)) && glm::all(glm::lessThanEqual(c.bounds.max, own.max + 0.05f));
        return false;
    };
    glm::vec3 from(xz.x, top + 0.5f, xz.y);
    for (int i = 0; i < 16; ++i) {
        RayHit hit;
        if (!scene_->world.collision.raycast(from, {0.0f, -1.0f, 0.0f}, 1000.0f, hit)) break;
        if (!mine(hit.collider)) return hit.point.y;
        from = hit.point - glm::vec3(0.0f, 0.01f, 0.0f);
    }
    if (doc_.contains("grid")) return gridFloorHeightIn(scene_->world.map, xz.x, xz.y, storey_);
    return scene_->world.terrain ? scene_->world.terrain->heightAt(xz.x, xz.y) : 0.0f;
}

// The entity's bottom (its box's lowest point, else its position) onto the floor under it.
void Editor::moveToGround() {
    json* it = blockSel_ ? nullptr : item();
    if (!it) return;
    const EntityId e = entityFor(selected_);
    const float y = entryHeight(selected_);
    float bottom = y, top = y;
    if (std::array<glm::vec3, 8> box; e != kNoEntity && entityBox(e, box)) {
        bottom = top = box[0].y;
        for (const glm::vec3& c : box) bottom = std::min(bottom, c.y), top = std::max(top, c.y);
    }
    const float ground = groundUnder(e, entryPos(*it), top);
    dragRecorded_ = false; // one undo step
    const glm::vec2 xz = entryPos(*it);
    moveTo({xz.x, y + ground - bottom, xz.y});
    status_ = std::format("On the ground at {:.2f} m", ground);
}

// x and z to the nearest multiple of `step` (a recentring: 0.5 m, 1 m).
void Editor::snapXZ(float step) {
    json* it = blockSel_ ? nullptr : item();
    if (!it) return;
    const glm::vec2 xz = entryPos(*it), to = glm::round(xz / step) * step;
    if (glm::length(to - xz) < 1e-4f) return;
    edit(false);
    setPos({to.x, entryHeight(selected_), to.y});
    status_ = std::format("Snapped to {:.2f}, {:.2f}", to.x, to.y);
}

glm::vec3 Editor::entryScaleOf(const json& e) { return entryScale(e); }

// An entity's scale (per axis, its own; level_pos.h), and its transform now; one undo step per drag.
void Editor::setScale(glm::vec3 s) {
    json* it = blockSel_ ? nullptr : item();
    if (!it) return;
    s = glm::max(s, glm::vec3(0.01f));
    const glm::vec3 was = entryScale(*it);
    if (glm::all(glm::lessThan(glm::abs(s - was), glm::vec3(1e-4f)))) return;
    if (!dragRecorded_) edit(false), dragRecorded_ = true;
    setEntryScale(*it, s);
    if (Transform* t = scene_->registry.get<Transform>(entityFor(selected_))) t->scale *= entryScale(*it) / was; // on screen now
    changed();
}

// An entity's scale from a handle's drag (1 m out doubles it): along its own `axis`, or all (-1).
void Editor::scaleEntityBy(int axis, float metres, bool fine) {
    const auto grown = [&](float start) { return std::max(0.1f, snapTo(start * (1.0f + metres), fine ? 0.01f : 0.05f)); };
    glm::vec3 s = scaleStart_;
    if (axis < 0) s = glm::vec3(grown(scaleStart_.x)) * (scaleStart_ / scaleStart_.x);
    else s[axis] = grown(scaleStart_[axis]);
    setScale(s);
}

// One of the selection's angles (degrees): its entry ("pitch" and "roll" kept only when tilted) and its
// transform now; one undo step per drag.
void Editor::setAngle(const char* key, float degrees) {
    json* it = item();
    if (!it) return;
    const std::string k = key;
    degrees = std::round(degrees * 10.0f) / 10.0f;
    if (std::abs(it->value(k, 0.0f) - degrees) < 1e-3f && (k == "yaw" || it->contains(k) || degrees == 0.0f)) return;
    if (!dragRecorded_) edit(false), dragRecorded_ = true;
    if (k != "yaw" && std::abs(degrees) < 1e-3f) it->erase(k);
    else (*it)[k] = degrees;
    if (Transform* t = blockSel_ ? nullptr : scene_->registry.get<Transform>(entityFor(selected_)))
        (k == "yaw" ? t->yawDeg : k == "pitch" ? t->pitchDeg : t->rollDeg) = degrees;
    changed();
}

// The same size on screen at any distance; fixed while a drag lasts (it would creep otherwise).
float Editor::gizmoLength(const Camera& cam) {
    if (gizmoDrag_ >= 0) return gizmoLen_;
    static const CVar* size = cvars().find("ed_gizmo_size"); // a part of the view's height
    const float fraction = std::clamp(size ? size->asFloat() : 0.14f, 0.03f, 0.5f);
    if (cam.ortho) return std::max(0.1f, cam.orthoHeight * fraction); // the same share of an ortho view's height
    return std::max(0.1f, gizmo3d::screenConstantLength(cam.position, gizmoAnchor(), cam.fovY, fraction));
}

int Editor::gizmoPick(const glm::vec3& origin, const glm::vec3& dir) {
    if (!gizmoShown()) return -1;
    gizmo3d::Handles h;
    h.origin = gizmoAnchor();
    h.length = gizmoLength(viewCamera());
    h.mode = static_cast<gizmo3d::Mode>(gizmo_);
    for (int a = 0; a < 3; ++a) h.axes[a] = gizmoAxis(a);
    for (int a = 0; a < 3; ++a) h.axisOn[a] = gizmoAxisOn(a);
    for (int i = 0; i < 3; ++i) h.ringAxes[i] = gizmoRingAxis(i), h.ringOn[i] = gizmoRingOn(i);
    return gizmo3d::pick(h, origin, dir, kPickRadius * h.length);
}

void Editor::gizmoBegin(const glm::vec3& origin, const glm::vec3& dir, int handle) {
    json* it = item();
    if (!it) return;
    gizmoLen_ = gizmoLength(viewCamera());
    gizmoDrag_ = handle;
    gizmoAnchor_ = gizmoAnchor();
    const int ring = gizmo3d::ringIndex(handle);
    gizmoDir_ = handle < 3 ? gizmoAxis(handle) : ring >= 0 ? gizmoRingAxis(ring) : gizmoAxis(handle - kPlane); // a plane: its normal; a ring: its axis
    gizmoStartYaw_ = it->value("yaw", 0.0f);
    gizmoStartPitch_ = it->value("pitch", 0.0f);
    gizmoStartRoll_ = it->value("roll", 0.0f);
    scaleStart_ = entryScale(*it);
    if (blockSel_) {
        gizmoStartPos_ = vec3Of((*it)["pos"]);
        gizmoStartSize_ = vec3Of((*it)["size"]);
    } else {
        const glm::vec2 xz = entryPos(*it);
        gizmoStartPos_ = {xz.x, entryHeight(selected_), xz.y};
    }
    const std::optional<float> at = ring >= 0 ? gizmo3d::ringAngleAbout(gizmoAnchor_, gizmoDir_, origin, dir)
                                              : gizmo3d::axisParam(gizmoAnchor_, gizmoDir_, origin, dir);
    gizmoStartParam_ = gizmoLastParam_ = at.value_or(0.0f);
    if (handle >= kPlane) gizmoStartHit_ = gizmoLastHit_ = gizmo3d::planeHit(gizmoAnchor_, gizmoDir_, origin, dir).value_or(gizmoAnchor_);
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
    if (const int ring = gizmo3d::ringIndex(gizmoDrag_); ring >= 0) { // the angle swept about the ring's axis (right-handed, as glm::rotate)
        if (const std::optional<float> a = gizmo3d::ringAngleAbout(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastParam_ = *a;
        const float swept = std::remainder(gizmoLastParam_ - gizmoStartParam_, glm::two_pi<float>());
        const char* key = ring == 1 ? "yaw" : ring == 0 ? "pitch" : "roll";
        const float start = ring == 1 ? gizmoStartYaw_ : ring == 0 ? gizmoStartPitch_ : gizmoStartRoll_;
        float angle = snapTo(start + glm::degrees(swept), fine ? 1.0f : 15.0f);
        angle = std::fmod(angle + 540.0f, 360.0f) - 180.0f;
        if (std::abs(it->value(key, 0.0f) - angle) < 1e-3f) return;
        record();
        if (ring != 1 && std::abs(angle) < 1e-3f) it->erase(key); // level files keep only real tilts
        else (*it)[key] = angle;
        if (Transform* t = blockSel_ ? nullptr : scene_->registry.get<Transform>(entityFor(selected_))) // on screen now
            (ring == 1 ? t->yawDeg : ring == 0 ? t->pitchDeg : t->rollDeg) = angle;
        changed();
        return;
    }
    if (gizmoDrag_ >= kPlane) { // across a plane: the ray's hit on it, moved from the grab (the other axis stays)
        if (const std::optional<glm::vec3> p = gizmo3d::planeHit(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastHit_ = *p;
        glm::vec3 delta = gizmoLastHit_ - gizmoStartHit_;
        if (glm::length(delta) > 200.0f) delta *= 200.0f / glm::length(delta); // a grazing ray: not off to the horizon
        const glm::vec3 to = gizmoStartPos_ + delta;
        const float step = fine ? snap_ * 0.25f : snap_;
        const int n = gizmoDrag_ - kPlane;
        glm::vec3 pos(snapTo(to.x, step), snapTo(to.y, step), snapTo(to.z, step));
        pos[n] = gizmoStartPos_[n]; // exactly where it was across the plane (no snapping drift)
        if (!blockSel_) return moveTo(pos);
        if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return;
        record();
        (*it)["pos"] = {round2(pos.x), round2(pos.y), round2(pos.z)};
        changed();
        return;
    }
    // Along a handle: where the ray passes closest to its line, in metres from the grab.
    if (const std::optional<float> t = gizmo3d::axisParam(gizmoAnchor_, gizmoDir_, origin, dir)) gizmoLastParam_ = *t;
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
    if (gizmo_ == Gizmo::Scale) { // an entity: along its own axis
        scaleEntityBy(gizmoDrag_, m, fine);
        return;
    }
    const glm::vec3 to = gizmoStartPos_ + gizmoDir_ * m;
    if (!blockSel_) { // entities: along the handle, X, Y and Z alike (snapped along it, the rest kept)
        glm::vec3 pos = gizmoStartPos_;
        for (int k = 0; k < 3; ++k)
            if (std::abs(gizmoDir_[k]) > 1e-4f) pos[k] = snapTo(to[k], step);
        return moveTo(pos);
    }
    const glm::vec3 pos(snapTo(to.x, step), snapTo(to.y, step), snapTo(to.z, step));
    if (glm::all(glm::lessThan(glm::abs(pos - vec3Of((*it)["pos"])), glm::vec3(1e-4f)))) return;
    record();
    (*it)["pos"] = {round2(pos.x), round2(pos.y), round2(pos.z)};
    changed();
}

void Editor::drawGizmo(Renderer& r) {
    if (!gizmoMeshes_[0]) {
        gizmoMeshes_[0] = r.createMesh(gizmo3d::arrowMesh());
        gizmoMeshes_[1] = r.createMesh(gizmo3d::scaleHandleMesh());
        gizmoMeshes_[2] = r.createMesh(gizmo3d::ringMesh());
        gizmoMeshes_[3] = r.createMesh(gizmo3d::cubeMesh());
    }
    if (!gizmoShown()) return;
    const glm::vec3 o = gizmoAnchor(); // where the selection is now (it follows a move)
    const float len = gizmoLength(viewCamera());
    const int lit = gizmoDrag_ >= 0 ? gizmoDrag_ : gizmoHover_;
    const glm::vec4 hot(1.0f, 0.96f, 0.55f, 1.0f);
    const glm::vec4 axisColor[3] = {{0.92f, 0.30f, 0.25f, 1.0f}, {0.42f, 0.86f, 0.35f, 1.0f}, {0.32f, 0.52f, 1.0f, 1.0f}};
    if (gizmo_ == Gizmo::Rotate) {
        const glm::vec4 ringColor[3] = {axisColor[0], glm::vec4(1.0f, 0.8f, 0.3f, 1.0f), axisColor[2]}; // pitch red, yaw amber, roll blue
        for (int i = 0; i < 3; ++i) {
            if (!gizmoRingOn(i)) continue;
            const glm::vec3 axis = gizmo3d::ringIndex(gizmoDrag_) == i ? gizmoDir_ : gizmoRingAxis(i);
            EditorOverlay::mesh(r, gizmoMeshes_[2], gizmo3d::axisTransform(o, axis, len), // the radius they are picked at
                              lit == gizmo3d::ringHandle(i) ? hot : ringColor[i]);
        }
        const float yaw = glm::radians(item()->value("yaw", 0.0f)); // where it faces now: local +x
        EditorOverlay::mesh(r, gizmoMeshes_[0], gizmo3d::axisTransform(o, {std::cos(yaw), 0.0f, -std::sin(yaw)}, len * 0.85f),
                          glm::vec4(1.0f, 0.8f, 0.3f, 0.6f));
    } else {
        const MeshHandle handle = gizmo_ == Gizmo::Scale ? gizmoMeshes_[1] : gizmoMeshes_[0];
        for (int a = 0; a < 3; ++a) {
            if (!gizmoAxisOn(a)) continue;
            const glm::vec3 axis = gizmoDrag_ == a ? gizmoDir_ : gizmoAxis(a);
            EditorOverlay::mesh(r, handle, gizmo3d::axisTransform(o, axis, len), lit == a ? hot : axisColor[a]);
        }
        if (gizmo_ == Gizmo::Move) { // the squares between two arrows: drag across that plane
            gizmo3d::Handles h;
            h.origin = o;
            h.length = len;
            for (int a = 0; a < 3; ++a) h.axes[a] = gizmoAxis(a);
            for (int n = 0; n < 3; ++n) {
                int a = 0, b = 0;
                gizmo3d::planeAxes(n, a, b);
                if (!gizmoAxisOn(a) || !gizmoAxisOn(b)) continue;
                const glm::vec4 c = lit == kPlane + n ? glm::vec4(hot.r, hot.g, hot.b, 0.85f) : glm::vec4(glm::vec3(axisColor[n]), 0.55f);
                EditorOverlay::mesh(r, gizmoMeshes_[3], gizmo3d::planeTransform(h, n), c);
            }
        }
    }
    EditorOverlay::mesh(r, gizmoMeshes_[3], glm::scale(glm::translate(glm::mat4(1.0f), o), glm::vec3(0.1f * len)), glm::vec4(1.0f));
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
    const float ground = scene_->world.terrain ? scene_->world.terrain->heightAt(base.x, base.z) : 0.0f;
    base.y = std::max(base.y, std::round(ground * 100.0f) / 100.0f);
    return base;
}

// The player start: a green post with an arrow the way the player will face.
void Editor::drawPlayerStart(Renderer& r) {
    const std::optional<SpawnPoint> s = playerStart();
    if (!s || !gizmoMeshes_[0]) return;
    const glm::vec3 eye = viewCamera().position; // standing on it: it would fill the view
    if (glm::length(glm::vec2(eye.x - s->position.x, eye.z - s->position.z)) < 1.0f) return;
    const glm::vec4 green(0.35f, 0.95f, 0.45f, 0.85f);
    EditorOverlay::mesh(r, gizmoMeshes_[3], glm::scale(glm::translate(glm::mat4(1.0f), s->position + glm::vec3(0.0f, 0.9f, 0.0f)), glm::vec3(0.12f, 1.8f, 0.12f)), green);
    const float yaw = glm::radians(s->yawDeg); // facing: forward is (-sin, -cos) in X / Z
    EditorOverlay::mesh(r, gizmoMeshes_[0], gizmo3d::axisTransform(s->position + glm::vec3(0.0f, 1.6f, 0.0f), {-std::sin(yaw), 0.0f, -std::cos(yaw)}, 0.8f), green);
}

// The chip's ghost: a translucent box where the block would land.
void Editor::drawChipGhost(Renderer& r) {
    if (!chipDrag_ || !chipOverView_ || !gizmoMeshes_[3]) return;
    const glm::vec3 size = glm::max(blockSize_, glm::vec3(0.05f));
    glm::mat4 m = glm::translate(glm::mat4(1.0f), chipBase_ + glm::vec3(0.0f, size.y * 0.5f, 0.0f));
    m = glm::rotate(m, glm::radians(chipYaw_), glm::vec3(0.0f, 1.0f, 0.0f)); // + yaw: local +x towards -Z
    EditorOverlay::mesh(r, gizmoMeshes_[3], glm::scale(m, size), glm::vec4(0.35f, 0.86f, 0.9f, 0.4f));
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

} // namespace dangine
