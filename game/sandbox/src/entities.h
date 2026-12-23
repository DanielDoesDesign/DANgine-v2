#pragma once
// Sandbox entities placed by the map: torches (animated light props), barrels (solid),
// gems (pickups). Drawn as billboard sprites.
#include <dangine/dangine.h>

#include <string>
#include <vector>

class Hud;
class Player;

struct Entity {
    std::string type;
    glm::vec3 position{0.0f};
    bool active = true; // false once a pickup is taken
    float phase = 0.0f; // animation offset so identical props do not move in lockstep
};

class Entities {
public:
    // Loads sprite textures and spawns the map's entities; solid ones get colliders.
    bool load(const dangine::GridMap& map, dangine::Renderer& renderer, dangine::CollisionWorld& world);
    void reset(); // pickups back, counters zeroed
    void update(const Player& player, Hud& hud);
    void draw(dangine::Renderer& renderer, double time) const;
    // Torches as point lights, for baking the map and lighting sprites.
    dangine::GridLighting lighting(const dangine::GridMap& map) const;
    void setLighting(const dangine::GridMap& map, dangine::GridLighting lighting);

    const std::vector<Entity>& list() const { return entities_; }
    int gemsTaken() const { return gemsTaken_; }
    int gemsTotal() const;

private:
    std::vector<Entity> entities_;
    dangine::TextureHandle torchTex_ = 0, barrelTex_ = 0, gemTex_ = 0;
    int gemsTaken_ = 0;
    std::vector<glm::vec3> light_; // per entity: light at its position (sprite tint)
};
