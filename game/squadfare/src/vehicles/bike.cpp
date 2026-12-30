#include "vehicles/bike.h"

#include "interaction/interaction.h"

#include <dangine/components.h>
#include <dangine/prefabs.h>
#include <dangine/vehicles/vehicle.h>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {
constexpr std::string_view kBike = "bike";
constexpr const char* kModel = "assets/models/vehicles/bike/bike.obj";
constexpr const char* kSheet = "assets/sprites/vehicles/bike.json"; // 8 directions, rendered from kModel
} // namespace

void registerBikes(Scene& scene) {
    Scene* s = &scene;
    PrefabRegistry& p = scene.prefabs;
    p.names = [prev = std::move(p.names)]() -> const std::vector<std::string_view>& {
        static std::vector<std::string_view> all;
        all = prev ? prev() : std::vector<std::string_view>();
        all.push_back(kBike);
        return all;
    };
    p.spawn = [s, prev = std::move(p.spawn)](std::string_view kind, const glm::vec3& at, float yawDeg) {
        if (kind != kBike) return prev ? prev(kind, at, yawDeg) : kNoEntity;
        vehicles::VehicleSpec spec; // the Vehicle defaults are the source's (Vehicle.gd's exports)
        spec.halfWidth = 1.1680298f * 0.5f; // CollisionShape3D's box: 1.168 x 0.979 x 1.745
        spec.height = 0.9790039f;
        const Agent bike = vehicles::spawnVehicle(*s, at, yawDeg, spec);
        Registry& reg = s->registry;
        reg.add<Name>(bike.id(), {"Bike"});
        if (s->renderer)
            if (const ModelAsset* m = s->assets.model(*s->renderer, kModel)) {
                reg.add<ModelVisual>(bike.id(), {.model = m});
                vehicles::setStandIn(*s, bike.id(), kSheet); // its baked look while upright (tools/vehicles/render_vehicle_sheet.py)
            }
        // The Interact area: a 1.782 m sphere 0.329 m over the origin (its node at 1.346, the shape 1.017 below).
        reg.add<Interactable>(bike.id(), {.prompt = "Ride Bike", .radius = 1.782f, .height = 3.564f, .centre = 0.329f,
                                          .promptLift = 1.346f, .action = "ride"});
        return bike.id();
    };
    p.group = [prev = std::move(p.group)](std::string_view kind) {
        if (kind == kBike) return std::string_view("Vehicles");
        return prev ? prev(kind) : std::string_view();
    };
}

} // namespace squadfare
