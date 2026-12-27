#pragma once
// The observer (Game/Core/ObserverController.gd, ObserverInputState.gd, CameraManager's observer
// mode): 2 s after the player dies the camera leaves the body for the nearest living ally; the wheel
// moves it to the next ally (focus_next_ally), and the left button respawns once the timer allows
// (manual_respawn). Back alive, the camera follows the player again.
#include <dangine/input.h>
#include <dangine/registry.h>
#include <dangine/scene.h>

#include <glm/vec3.hpp>
#include <optional>
#include <vector>

namespace squadfare {

class Observer {
public:
    // Each tick: where the camera should follow instead of the player (none: the player).
    std::optional<glm::vec3> update(dangine::Scene& scene, dangine::Input& in);
    bool observing() const { return observing_; }

private:
    bool observing_ = false;
    std::vector<dangine::EntityId> allies_; // _observer_ally_list, nearest first
    int index_ = 0;
};

} // namespace squadfare
