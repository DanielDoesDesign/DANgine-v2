#include "buildings/placement.h"
#include "common/logging.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "common/team.h"
#include "agents/movement/move_actions.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/draw.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
constexpr float kReach = 6.0f;    // metres from the player's feet to the tile centre
constexpr float kFlat = 0.05f;    // the footprint's corners within this of its centre's height
constexpr float kCoverage = 0.5f; // the ghost's share of pixels drawn
constexpr float kOcc = 0.5f;      // WorldData.OCC_SCALE 2: the occupancy cells the ghost snaps to
constexpr int kPaddingRings = 3;  // grid.gd PADDING_RINGS
constexpr float kRingAlpha[kPaddingRings] = {0.15f, 0.10f, 0.05f};
constexpr float kPreviewLift = 0.03f;

// The footprint's half size on the ground: its occupancy cells, else its box.
glm::vec2 footprintHalf(const std::string& kind) {
    const int cells = buildingFootprint(kind);
    return cells > 0 ? glm::vec2(cells * kOcc * 0.5f) : math::flat(buildingSize(kind)) * 0.5f;
}
} // namespace

void Placement::init(Scene& scene, Occupancy& occ) {
    scene_ = &scene;
    occ_ = &occ;
    console().addCommand("sf_place", "sf_place: toggle building placement (the B key)",
                         [this](const Console::Args&, std::string& out) {
                             on_ = !on_;
                             out += on_ ? "placing\n" : "not placing\n";
                         });
    console().addCommand("sf_place_at", "sf_place_at <x> <z>: build a small turret at that tile for the player's team, as a click would",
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

glm::vec3 Placement::snap(float x, float z) const {
    // G_GhostPlacer: the occupancy cell's centre, at the height of the tile's centre (get_center_height).
    const glm::vec2 p = math::snapToCell({x, z}, kOcc, occ_->ground.min);
    const glm::vec2 tile = math::snapToCell(p, 1.0f, occ_->ground.min); // tiles are 1 m from the level's corner
    return math::unflat(p, occ_->ground.heightAt(tile.x, tile.y));
}

bool Placement::cellFree(const glm::vec2& centre) const {
    const math::Rect2 cell = math::Rect2::centred(centre, glm::vec2(kOcc * 0.5f - 0.01f));
    if (occ_->grid.occupant(occ_->grid.cellAt(math::unflat(centre, 0.0f))) != kNoEntity) return false;
    bool free = true;
    scene_->registry.each<Building, Transform>([&](EntityId, Building& b, Transform& t) {
        if (free && footprintOf(b, t.position).overlaps(cell)) free = false;
    });
    return free;
}

std::string Placement::whyNot(const glm::vec3& at, const glm::vec3& feet) const {
    const glm::vec2 half = footprintHalf(kind_);
    const math::Rect2 area = math::Rect2::centred(math::flat(at), half);
    const ProbedGround& g = occ_->ground;
    if (g.bounded() && !area.inside({g.min, g.max})) return "outside the level";
    if (math::flatDistance(at, feet) > kReach) return "too far";
    for (const glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
        if (!buildingRequiresFlat(kind_)) break; // requires_flat false: any ground (the resource node)
        const glm::vec2 p = area.centre() + c * (half - 0.05f);
        if (std::abs(g.heightAt(p.x, p.y) - at.y) > kFlat) return "not flat";
    }
    std::string why;
    scene_->registry.each<cb::Hurtbox, Transform>([&](EntityId e, cb::Hurtbox& hb, Transform& t) {
        if (!why.empty()) return;
        if (const Building* b = scene_->registry.get<Building>(e)) { // box against box
            if (footprintOf(*b, t.position).overlaps(area)) why = "a building is there";
        } else if (math::Rect2::centred(math::flat(t.position), glm::vec2(hb.radius)).overlaps(area)) {
            why = "someone is there";
        }
    });
    if (!why.empty()) return why;
    if (!carrying_ && teamGold(kPlayerTeam) < buildingCost(kind_)) return "not enough gold"; // carried: already paid for
    return "";
}

std::string Placement::placeAt(float x, float z, const glm::vec3& feet) {
    const glm::vec3 at = snap(x, z);
    if (std::string why = whyNot(at, feet); !why.empty()) return why;
    spendGold(kPlayerTeam, buildingCost(kind_));
    placeBuilding(*scene_, kind_, at, kPlayerTeam);
    return "";
}

void Placement::carry(const std::string& kind) {
    kind_ = kind;
    on_ = carrying_ = true;
}

void Placement::stopCarry() {
    if (!carrying_) return;
    carrying_ = on_ = shown_ = false;
    kind_ = "small_turret"; // the player's carried_building (PlayerAgent.tscn: SmallTurret)
}

void Placement::update(const glm::vec3* cursor, const glm::vec3& feet) {
    feet_ = feet;
    Input& in = input();
    const PlayerInput* intent = localIntent(*scene_);
    const bool place = intent && intent->hit(moveActions().place); // place_mode (game_keys.h)
    if (carrying_) { // carry_state_machine.gd _tick_ghost_placing: place_mode confirms (Escape drops: carry.h)
        shown_ = cursor != nullptr;
        if (shown_) {
            at_ = snap(cursor->x, cursor->z);
            ok_ = whyNot(at_, feet).empty();
        }
        if (place) {
            if (shown_ && ok_) {
                const dangine::EntityId built = placeBuilding(*scene_, kind_, at_, kPlayerTeam);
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
    shown_ = on_ && cursor;
    if (!shown_) return;
    at_ = snap(cursor->x, cursor->z);
    ok_ = whyNot(at_, feet).empty();
    if (ok_ && in.pressed(Key::MouseLeft)) {
        placeAt(at_.x, at_.z, feet);
        ok_ = whyNot(at_, feet).empty(); // the tile is taken now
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
