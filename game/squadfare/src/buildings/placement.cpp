#include "buildings/placement.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "common/team.h"
#include "agents/input/key_cvar.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <format>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
KeyCvar placeKey{"sf_key_place"}; // place_mode: Mouse 4 (game_keys.h)
constexpr float kReach = 6.0f;    // metres from the player's feet to the tile centre
constexpr float kFlat = 0.05f;    // the footprint's corners within this of its centre's height
constexpr float kCoverage = 0.5f; // the ghost's share of pixels drawn
} // namespace

void Placement::init(Scene& scene, Occupancy& occ) {
    scene_ = &scene;
    occ_ = &occ;
    console().addCommand("sf_place", "sf_place: toggle building placement (the B key)",
                         [this](const Console::Args&, std::string& out) {
                             on_ = !on_;
                             out += on_ ? "placing\n" : "not placing\n";
                         });
    console().addCommand("sf_place_at", "sf_place_at <x> <z>: build a turret at that tile for the player's team, as a click would",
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
    const glm::vec2 p = math::snapToCell({x, z}, 1.0f, occ_->ground.min); // tiles are 1 m from the level's corner
    return math::unflat(p, occ_->ground.heightAt(p.x, p.y));
}

std::string Placement::whyNot(const glm::vec3& at, const glm::vec3& feet) const {
    const glm::vec2 half = math::flat(buildingSize(kind_)) * 0.5f;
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
    kind_ = "turret"; // the player's carried_building (PlayerAgent.tscn: small_turret)
}

void Placement::update(const glm::vec3* cursor, const glm::vec3& feet) {
    feet_ = feet;
    Input& in = input();
    const auto k = placeKey.get();
    if (carrying_) { // carry_state_machine.gd _tick_ghost_placing: place_mode confirms (Escape drops: carry.h)
        shown_ = cursor != nullptr;
        if (shown_) {
            at_ = snap(cursor->x, cursor->z);
            ok_ = whyNot(at_, feet).empty();
        }
        if (k && in.pressed(*k)) {
            if (shown_ && ok_) {
                placeBuilding(*scene_, kind_, at_, kPlayerTeam);
                placed_ = true;
                stopCarry();
            } else {
                log::info("squadfare: can't place the carried {} there", kind_); // report_placement_failure
            }
        }
        return;
    }
    if (k && in.pressed(*k)) on_ = !on_;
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
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.drawMeshDithered(model->meshes[i], model->textures[i], m, tint, kCoverage);
}

} // namespace squadfare
