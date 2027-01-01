#include "buildings/placement.h"
#include "common/logging.h"
#include "buildings/actions.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "common/team.h"
#include "agents/movement/move_actions.h"
#include "ui/overlays/overlay_zoom.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kCoverage = 0.5f; // the ghost's share of pixels drawn
constexpr float kOcc = 0.5f;      // WorldData.OCC_SCALE 2: the occupancy cells the ghost snaps to
constexpr int kPaddingRings = 3;  // grid.gd PADDING_RINGS
constexpr float kRingAlpha[kPaddingRings] = {0.15f, 0.10f, 0.05f};
constexpr float kPreviewLift = 0.03f;
constexpr float kCharW = 6.0f, kLineH = 12.0f; // the reason's text, as the interaction prompt

// The footprint's half size on the ground: its occupancy cells, else its box.
glm::vec2 footprintHalf(const std::string& kind) {
    const int cells = buildingFootprint(kind);
    return cells > 0 ? glm::vec2(cells * kOcc * 0.5f) : math::flat(buildingSize(kind)) * 0.5f;
}
} // namespace

void Placement::init(Scene& scene, Occupancy& occ) {
    scene_ = &scene;
    occ_ = &occ;
    console().addCommand("sf_place", "sf_place [kind]: toggle building placement (sf_key_place); with a kind (assets/prefabs/buildings: small_turret, gem_extractor...), place that kind from now on",
                         [this](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) {
                                 if (carrying_) return void(out += "carrying a building\n");
                                 if (buildingSize(a[1]) == glm::vec3(0.0f)) return void(out += "no such kind\n");
                                 kind_ = a[1];
                                 on_ = true;
                             } else {
                                 on_ = !on_;
                             }
                             out += on_ ? std::format("placing {} ({} gems)\n", kind_, buildingCost(kind_)) : "not placing\n";
                         });
    console().addCommand("sf_place_at", "sf_place_at <x> <z>: build the kind being placed (sf_place; a small turret at first) at that tile for the player's team, as a click would",
                         [this](const Console::Args& a, std::string& out) {
                             if (a.size() < 3) return void(out += "usage: sf_place_at <x> <z>\n");
                             const std::string why = placeAt(std::stof(a[1]), std::stof(a[2]), feet_);
                             out += why.empty() ? "built\n" : why + "\n";
                         });
    watch("sf_placing", [this] { return on_ ? 1.0 : 0.0; }, "Squadfare: 1 while placing a building (sf_key_place: Mouse 4)");
    watch("sf_ghost_ok", [this] { return shown_ && ok_ ? 1.0 : 0.0; }, "Squadfare: 1 when the placement ghost may build where it is");
    watch("sf_ghost_x", [this] { return at_.x; }, "Squadfare: the placement ghost's tile centre, x");
    watch("sf_ghost_z", [this] { return at_.z; }, "Squadfare: the placement ghost's tile centre, z");
}

glm::vec3 Placement::snap(float x, float z) const { return buildSpot(*occ_, x, z); } // the actions' spot (actions.h)

bool Placement::cellFree(const glm::vec2& centre) const {
    const math::Rect2 cell = math::Rect2::centred(centre, glm::vec2(kOcc * 0.5f - 0.01f));
    if (occ_->grid.occupant(occ_->grid.cellAt(math::unflat(centre, 0.0f))) != kNoEntity) return false;
    bool free = true;
    scene_->registry.each<Building, Transform>([&](EntityId, Building& b, Transform& t) {
        if (free && footprintOf(b, t.position).overlaps(cell)) free = false;
    });
    return free;
}

// The player builds as any agent does (actions.h): the same rules, the player as the actor.
std::string Placement::whyNot(const glm::vec3& at, const glm::vec3&) const {
    return whyNotBuild(*scene_, *occ_, scene_->playerEntity, kind_, at, carrying_); // carried: already paid for
}

std::string Placement::placeAt(float x, float z, const glm::vec3&) {
    std::string why;
    build(*scene_, *occ_, scene_->playerEntity, kind_, snap(x, z), &why);
    return why;
}

void Placement::carry(const std::string& kind, int team) {
    kind_ = kind;
    carriedTeam_ = team;
    on_ = carrying_ = true;
}

void Placement::stopCarry() {
    if (!carrying_) return;
    carrying_ = on_ = shown_ = false;
    kind_ = "small_turret"; // the player's carried_building (PlayerAgent.tscn: SmallTurret)
}

bool Placement::choose(const std::string& kind) {
    if (carrying_ || buildingCost(kind) <= 0) return false;
    kind_ = kind;
    return true;
}

void Placement::update(const glm::vec3* cursor, const glm::vec3& feet, bool clickFree) {
    feet_ = feet;
    Input& in = input();
    const PlayerInput* intent = localIntent(*scene_);
    const bool place = intent && intent->hit(moveActions().place); // place_mode (game_keys.h)
    if (carrying_) { // carry_state_machine.gd _tick_ghost_placing: place_mode confirms (Escape drops: carry.h)
        shown_ = cursor != nullptr;
        if (shown_) {
            at_ = snap(cursor->x, cursor->z);
            why_ = whyNot(at_, feet);
            ok_ = why_.empty();
        }
        if (place) {
            if (shown_ && ok_) {
                const dangine::EntityId built = build(*scene_, *occ_, scene_->playerEntity, kind_, at_, nullptr, true, carriedTeam_); // carried: free, its own team
                placed_ = true;
                kInteractionsLog.at(built).info("Building placed: {}", kind_); // G_PlacementService
                stopCarry();
            } else {
                kInteractionsLog.info("can't place the carried {} there", kind_); // report_placement_failure
            }
        }
        return;
    }
    if (place) on_ = !on_;
    if (in.pressed(Key::Escape)) on_ = false;
    if (on_ && intent) { // the build menu's keys: Menu up / Menu down cycle the buildable kinds
        static const PlayerAction menuUp = playerAction("menu_up"), menuDown = playerAction("menu_down");
        const int step = intent->hit(menuDown) ? 1 : intent->hit(menuUp) ? -1 : 0;
        if (const std::vector<std::string> kinds = buildableKinds(); step != 0 && !kinds.empty()) {
            const auto it = std::find(kinds.begin(), kinds.end(), kind_);
            const int i = it == kinds.end() ? 0 : static_cast<int>(it - kinds.begin()) + step;
            const int n = static_cast<int>(kinds.size());
            kind_ = kinds[static_cast<std::size_t>(((i % n) + n) % n)];
        }
    }
    shown_ = on_ && cursor;
    if (!shown_) return;
    at_ = snap(cursor->x, cursor->z);
    why_ = whyNot(at_, feet);
    ok_ = why_.empty();
    if (ok_ && clickFree && in.pressed(Key::MouseLeft)) {
        placeAt(at_.x, at_.z, feet);
        why_ = whyNot(at_, feet);
        ok_ = why_.empty(); // the tile is taken now
    }
}

void Placement::draw(Renderer& r) const {
    if (!shown_) return;
    const ModelAsset* model = scene_->assets.model(r, "assets/models/box.obj");
    if (!model) return;
    const glm::mat4 m = glm::scale(glm::translate(glm::mat4(1.0f), at_), buildingSize(kind_));
    const glm::vec4 tint = ok_ ? glm::vec4(0.35f, 1.4f, 0.45f, 1.0f) : glm::vec4(1.5f, 0.3f, 0.25f, 1.0f);
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.world().drawMeshDithered(model->meshes[i], model->textures[i], m, tint, kCoverage);
    drawPreview();
}

void Placement::drawReason(const Canvas2D& r, const pixelcam::PixelCamera& camera) const {
    if (!shown_ || ok_ || why_.empty()) return;
    const pixelcam::ScreenAnchor a = overlayAnchor(camera, at_ + glm::vec3(0.0f, buildingSize(kind_).y + 0.3f, 0.0f)); // sf_overlay_zoom
    const float fade = overlayFade(camera);
    if (!a.inFront || fade <= 0.0f) return;
    const float ts = overlayTextScale(camera, a), o = std::max(ts, 1.0f);
    const float x = a.at.x - static_cast<float>(why_.size()) * kCharW * ts * 0.5f, y = a.at.y - kLineH * 0.5f * ts;
    for (const glm::vec2 d : {glm::vec2(-1, 0), glm::vec2(1, 0), glm::vec2(0, -1), glm::vec2(0, 1)})
        draw::screenText(r, x + d.x * o, y + d.y * o, why_, {0.0f, 0.0f, 0.0f, fade}, ts);
    draw::screenText(r, x, y, why_, {1.0f, 0.4f, 0.35f, fade}, ts);
}

void Placement::drawPreview() const {
    // grid.gd update_placement_preview: the footprint's cells green when free, red when not; then three
    // rings of outlines round it, white (red when taken), dimmer outwards.
    const int cells = std::max(1, static_cast<int>(std::lround(footprintHalf(kind_).x * 2.0f / kOcc)));
    const glm::vec2 half(kOcc * 0.5f);
    const float y = at_.y + kPreviewLift;
    for (int ring = -1; ring < kPaddingRings; ++ring) { // -1: the footprint itself
        // The cells' offsets from the pivot, as get_occupied_grid_positions (x - size / 2), grown by the ring.
        const int lo = -(cells / 2) - (ring + 1), hi = (cells - 1) / 2 + (ring + 1);
        for (int dz = lo; dz <= hi; ++dz)
            for (int dx = lo; dx <= hi; ++dx) {
                if (ring >= 0 && dx != lo && dx != hi && dz != lo && dz != hi) continue; // a ring: its edge only
                const glm::vec2 c = math::flat(at_) + glm::vec2(dx, dz) * kOcc;
                const bool free = cellFree(c);
                glm::vec4 colour;
                if (ring < 0) colour = free ? glm::vec4(0.0f, 1.0f, 0.2f, 0.25f) : glm::vec4(1.0f, 0.1f, 0.1f, 0.25f);
                else colour = free ? glm::vec4(1.0f, 1.0f, 1.0f, kRingAlpha[ring]) : glm::vec4(1.0f, 0.1f, 0.1f, kRingAlpha[ring]);
                draw::rect(math::unflat(c, y), half * (ring < 0 ? 0.9f : 1.0f), {.colour = colour});
            }
    }
}

} // namespace squadfare
