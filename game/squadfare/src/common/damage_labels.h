#pragma once
// Floating damage numbers (common/damage_labels.gd + floating_numbers.gd): each hit that dealt damage
// shows its number over the target, rising 0.6 m over 0.75 s (ease-out quart) on the screen layer.
#include <dangine/renderer.h>

#include <glm/vec3.hpp>
#include <vector>

namespace dangine::pixelcam {
class PixelCamera;
}

namespace squadfare {

class DamageLabels {
public:
    void init(); // subscribes to the combat module's hits
    void update(float dt);
    void clear() { numbers_.clear(); }
    std::size_t count() const { return numbers_.size(); }
    // Inside the pixel camera's screen UI (beginScreenUI .. endScreenUI).
    void draw(const dangine::pixelcam::PixelCamera& camera, const dangine::Canvas2D& r) const;

private:
    struct Number {
        glm::vec3 at{0.0f};
        int value = 0;
        float age = 0.0f;
    };
    std::vector<Number> numbers_;
};

} // namespace squadfare
