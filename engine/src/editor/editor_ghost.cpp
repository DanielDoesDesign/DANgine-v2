// The Place tool's ghost: the prefab as it will stand, tinted green where it may go and red where not,
// before a click puts it in the level. It faces the world (yaw 0) until Rotate left turns it.
//
// A game's prefab with a footprint (EditorHooks::footprint) goes on its placement grid
// (EditorHooks::entityGrid): the ghost's pivot on a cell's centre, its N x N cells shown under it with
// three dimmer rings round them, red where another placed entity's footprint already is, and the whole
// ghost red when a cell is taken or (a flat footprint) the ground under its cells is not level. Anything
// else (the engine's own prefabs, a game prefab without a footprint) goes where the cursor is, at the
// editor's snap. Occupancy is counted from the document's entities, never saved.
#include <dangine/editor/editor.h>
#include <dangine/prefab_look.h>

#include <dangine/editor/editor_math.h>
#include <dangine/editor/overlay.h>
#include <dangine/cvar.h>
#include <dangine/input.h>
#include <dangine/level_pos.h>
#include <dangine/primitives.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>

#include <cmath>
#include <format>

namespace dangine {

using json = nlohmann::ordered_json;

namespace {
constexpr float kFlat = 0.05f;    // a flat footprint's cells within this of its pivot's height
constexpr int kPaddingRings = 3;  // the rings of cells shown round the footprint
constexpr float kRingAlpha[kPaddingRings] = {0.15f, 0.10f, 0.05f};
constexpr float kCellLift = 0.03f; // the cells just above the ground
const glm::vec4 kOk{0.75f, 1.25f, 0.75f, 0.7f}, kNo{1.4f, 0.45f, 0.4f, 0.7f}; // times what it shows

// The footprint's cells from its pivot cell: x - size / 2 .. as a game's grid counts them.
int cellsLo(int cells) { return -(cells / 2); }
int cellsHi(int cells) { return (cells - 1) / 2; }
} // namespace

EditorHooks::Footprint Editor::footprintOf(std::string_view prefab) const {
    if (hooks_.entityGrid <= 0.0f || !hooks_.footprint || scene_->prefabs.isEngine(prefab)) return {};
    return hooks_.footprint(prefab);
}

bool Editor::placeCellFree(glm::vec2 centre) const {
    const float g = hooks_.entityGrid;
    if (g <= 0.0f) return true;
    const glm::vec2 o = hooks_.entityGridOrigin;
    if (const std::uint64_t rev = revision_ + reloads_ * 1000003u; takenFor_ != rev) { // the placed footprints, once per change
        takenFor_ = rev;
        takenCells_.clear();
        const auto it = doc_.find("entities");
        if (it != doc_.end() && it->is_array())
            for (int i = 0; i < static_cast<int>(it->size()); ++i) {
                const json& e = (*it)[static_cast<std::size_t>(i)];
                if (parentIndex(i) >= 0 || !e.contains("type")) continue; // a child moves with its parent
                const int cells = footprintOf(e["type"].get<std::string>()).cells;
                if (cells <= 0) continue;
                const glm::ivec2 pivot(glm::floor((entryXZ(e) - o) / g));
                for (int dz = cellsLo(cells); dz <= cellsHi(cells); ++dz)
                    for (int dx = cellsLo(cells); dx <= cellsHi(cells); ++dx) takenCells_.insert({pivot.x + dx, pivot.y + dz});
            }
    }
    const glm::ivec2 c(glm::floor((centre - o) / g));
    return !takenCells_.contains({c.x, c.y});
}

Editor::PlaceSpot Editor::placeSpot(const std::string& prefab, glm::vec3 point) const {
    PlaceSpot s;
    const EditorHooks::Footprint fp = footprintOf(prefab);
    if (fp.cells <= 0) { // free: where the cursor is, at the editor's snap
        s.at = {snapTo(point.x, snap_), point.y, snapTo(point.z, snap_)};
        return s;
    }
    const float g = hooks_.entityGrid;
    const glm::vec2 pivot = entityOnGrid({point.x, point.z});
    s.cells = fp.cells;
    s.at = {pivot.x, floorAt(pivot), pivot.y};
    for (int dz = cellsLo(fp.cells); dz <= cellsHi(fp.cells) && s.ok; ++dz)
        for (int dx = cellsLo(fp.cells); dx <= cellsHi(fp.cells) && s.ok; ++dx) {
            const glm::vec2 c = pivot + glm::vec2(dx, dz) * g;
            if (!placeCellFree(c)) s.ok = false, s.why = "something is there";
            else if (fp.flat && std::abs(floorAt(c) - s.at.y) > kFlat) s.ok = false, s.why = "not flat";
        }
    return s;
}

void Editor::placeAtSpot(glm::vec3 point) {
    const std::string prefab = prefabName();
    const PlaceSpot s = placeSpot(prefab, point);
    if (!s.ok) {
        status_ = std::format("Can't place {} there: {}", prefab, s.why);
        return;
    }
    if (!place(prefab, s.at, placeYaw_)) return;
    toSelect(); // one at a time
}


float Editor::rotateStep() const {
    static const CVar* step = cvars().find("ed_place_step");
    return step ? std::max(step->asFloat(), 1.0f) : 90.0f;
}

void Editor::rotateLeft(bool back) {
    if (placing()) { // a game's grid placing always turns 90
        const float deg = footprintOf(prefabName()).cells > 0 ? 90.0f : rotateStep();
        placeYaw_ = std::fmod(placeYaw_ + (back ? -deg : deg) + 360.0f, 360.0f);
        status_ = std::format("Placing at {:.0f} deg", placeYaw_);
    } else if (state_ == EditState::Select && item()) { // a mode (a game's tile brush) reads the key itself
        const float deg = blockSel_ ? 90.0f : rotateStep();
        rotate(back ? -deg : deg);
    }
}

// What the prefab draws: its look's meshes (PrefabRegistry::look, prefab_look.h), the same list its
// thumbnail renders; a small box when it does not say. Nothing is spawned.
const std::vector<LookMesh>& Editor::ghostPartsOf(Renderer& r, const std::string& prefab) {
    if (const auto it = ghostParts_.find(prefab); it != ghostParts_.end()) return it->second;
    bool said = false;
    std::vector<LookMesh>& parts = ghostParts_[prefab] = prefabMeshes(r, scene_->assets, scene_->prefabs, prefab, &said);
    ghostWhat_[prefab] = said ? std::format("its look: {} meshes", parts.size()) : "no look (PrefabRegistry::look): a small box";
    return parts;
}

std::optional<glm::vec3> Editor::ghostPoint() const {
    if (input().mouseCaptured() && !looking_) { // the crosshair
        const Camera cam = viewCamera();
        const std::optional<Hit> h = castRay(cam.position, cam.forward());
        return h && !h->wall ? std::optional<glm::vec3>(h->point) : std::nullopt;
    }
    return cursorHit_ && !cursorHit_->wall ? std::optional<glm::vec3>(cursorHit_->point) : std::nullopt;
}

void Editor::drawPlaceGhost(Renderer& r) {
    ghostDrawn_ = 0;
    if (!placing() || !gizmoMeshes_[3]) return;
    const std::string prefab = prefabName();
    const std::optional<glm::vec3> point = ghostPoint();
    if (prefab.empty() || !point) return;
    const PlaceSpot s = placeSpot(prefab, *point);
    const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), s.at), glm::radians(placeYaw_), {0.0f, 1.0f, 0.0f});
    const glm::vec4 tint = s.ok ? kOk : kNo;
    ghostDrawn_ = s.ok ? 1 : 2;
    for (const LookMesh& p : ghostPartsOf(r, prefab)) EditorOverlay::textured(r, p.mesh, p.texture, base * p.local, tint * glm::vec4(p.colour, 1.0f));
    if (s.cells <= 0) return;
    // The footprint's cells green where free and red where not; three rings of cells round them,
    // white (red where taken), dimmer outwards.
    const float g = hooks_.entityGrid;
    const glm::vec2 pivot(s.at.x, s.at.z);
    for (int ring = -1; ring < kPaddingRings; ++ring) { // -1: the footprint itself
        const int lo = cellsLo(s.cells) - (ring + 1), hi = cellsHi(s.cells) + (ring + 1);
        for (int dz = lo; dz <= hi; ++dz)
            for (int dx = lo; dx <= hi; ++dx) {
                if (ring >= 0 && dx != lo && dx != hi && dz != lo && dz != hi) continue; // a ring: its edge only
                const glm::vec2 c = pivot + glm::vec2(dx, dz) * g;
                const bool free = placeCellFree(c);
                glm::vec4 colour;
                if (ring < 0) colour = free ? glm::vec4(0.0f, 1.0f, 0.2f, 0.3f) : glm::vec4(1.0f, 0.1f, 0.1f, 0.3f);
                else colour = free ? glm::vec4(1.0f, 1.0f, 1.0f, kRingAlpha[ring]) : glm::vec4(1.0f, 0.1f, 0.1f, kRingAlpha[ring]);
                const float size = g * (ring < 0 ? 0.9f : 0.96f);
                const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.0f), {c.x, floorAt(c) + kCellLift, c.y}), {size, 0.01f, size});
                EditorOverlay::mesh(r, gizmoMeshes_[3], m, colour);
            }
    }
}

} // namespace dangine
