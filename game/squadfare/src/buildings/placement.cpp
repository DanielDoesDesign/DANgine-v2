#include "buildings/placement.h"
#include "buildings/building.h"
#include "buildings/economy.h"
#include "combat.h"

#include <dangine/combat/damage.h>
#include <dangine/console.h>
#include <dangine/components.h>
#include <dangine/devtools.h>
#include <dangine/input.h>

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
    watch("sf_placing", [this] { return on_ ? 1.0 : 0.0; }, "Squadfare: 1 while placing a building (B)");
    watch("sf_ghost_ok", [this] { return shown_ && ok_ ? 1.0 : 0.0; }, "Squadfare: 1 when the placement ghost may build where it is");
    watch("sf_ghost_x", [this] { return at_.x; }, "Squadfare: the placement ghost's tile centre, x");
    watch("sf_ghost_z", [this] { return at_.z; }, "Squadfare: the placement ghost's tile centre, z");
}

glm::vec3 Placement::snap(float x, float z) const {
    const glm::vec2 origin = occ_->ground.min; // tiles are 1 m from the level's corner
    const float sx = origin.x + std::floor(x - origin.x) + 0.5f, sz = origin.y + std::floor(z - origin.y) + 0.5f;
    return {sx, occ_->ground.heightAt(sx, sz), sz};
}

std::string Placement::whyNot(const glm::vec3& at, const glm::vec3& feet) const {
    const glm::vec3 size = buildingSize(kind_);
    const glm::vec2 half(size.x * 0.5f, size.z * 0.5f);
    const ProbedGround& g = occ_->ground;
    if (g.bounded() && (at.x - half.x < g.min.x || at.z - half.y < g.min.y || at.x + half.x > g.max.x || at.z + half.y > g.max.y))
        return "outside the level";
    if (std::hypot(at.x - feet.x, at.z - feet.z) > kReach) return "too far";
    for (const glm::vec2 c : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(-1, 1), glm::vec2(1, 1)}) {
        const glm::vec2 p = glm::vec2(at.x, at.z) + c * (half - 0.05f);
        if (std::abs(g.heightAt(p.x, p.y) - at.y) > kFlat) return "not flat";
    }
    std::string why;
    scene_->registry.each<cb::Hurtbox, Transform>([&](EntityId e, cb::Hurtbox& hb, Transform& t) {
        if (!why.empty()) return;
        if (const Building* b = scene_->registry.get<Building>(e)) { // box against box
            if (std::abs(t.position.x - at.x) < (b->size.x * 0.5f + half.x) && std::abs(t.position.z - at.z) < (b->size.z * 0.5f + half.y))
                why = "a building is there";
        } else if (std::abs(t.position.x - at.x) < half.x + hb.radius && std::abs(t.position.z - at.z) < half.y + hb.radius) {
            why = "someone is there";
        }
    });
    if (!why.empty()) return why;
    if (teamGold(kPlayerTeam) < buildingCost(kind_)) return "not enough gold";
    return "";
}

std::string Placement::placeAt(float x, float z, const glm::vec3& feet) {
    const glm::vec3 at = snap(x, z);
    if (std::string why = whyNot(at, feet); !why.empty()) return why;
    spendGold(kPlayerTeam, buildingCost(kind_));
    placeBuilding(*scene_, kind_, at, kPlayerTeam);
    return "";
}

void Placement::update(const glm::vec3* cursor, const glm::vec3& feet) {
    feet_ = feet;
    Input& in = input();
    if (in.pressed(Key::B)) on_ = !on_;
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
