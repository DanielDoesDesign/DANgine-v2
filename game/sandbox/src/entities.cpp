#include "entities.h"

#include "hud.h"
#include "player.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

namespace {
constexpr float kBarrelHalf = 0.4f;
constexpr float kBarrelHeight = 1.1f;
constexpr float kPickupRadius = 0.7f;
} // namespace

bool Entities::load(const dangine::GridMap& map, dangine::Renderer& r, dangine::CollisionWorld& world) {
    torchTex_ = dangine::loadTexture(r, "assets/textures/torch.png");
    barrelTex_ = dangine::loadTexture(r, "assets/textures/barrel.png");
    gemTex_ = dangine::loadTexture(r, "assets/textures/gem.png");
    entities_.clear();
    float phase = 0.0f;
    for (const dangine::MapEntity& e : map.entities) {
        if (e.type != "torch" && e.type != "barrel" && e.type != "gem" && e.type != "chest") {
            dangine::log::warn("sandbox: unknown entity type '{}' ignored", e.type);
            continue;
        }
        entities_.push_back({e.type, e.position, e.yawDeg, true, phase});
        phase += 0.37f;
        if (e.type == "barrel") {
            world.addBox({e.position + glm::vec3(-kBarrelHalf, 0.0f, -kBarrelHalf),
                          e.position + glm::vec3(kBarrelHalf, kBarrelHeight, kBarrelHalf)});
        }
    }
    // Models: loaded once, collider from the rotated bounds of each instance.
    std::string error;
    if (!dangine::loadObjModel("assets/models/chest.obj", chestModel_, error)) {
        dangine::log::error("sandbox: chest model: {}", error);
        return false;
    }
    chestTextures_.clear();
    for (const dangine::ModelPart& part : chestModel_.parts) {
        chestTextures_.push_back(part.texture.empty() ? 0 : dangine::loadTexture(r, part.texture));
    }
    for (const Entity& e : entities_) {
        if (e.type != "chest") continue;
        const glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), e.position), glm::radians(e.yawDeg), {0, 1, 0});
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int i = 0; i < 8; ++i) {
            const glm::vec3 c((i & 1) ? chestModel_.boundsMax.x : chestModel_.boundsMin.x,
                              (i & 2) ? chestModel_.boundsMax.y : chestModel_.boundsMin.y,
                              (i & 4) ? chestModel_.boundsMax.z : chestModel_.boundsMin.z);
            const glm::vec3 p = glm::vec3(m * glm::vec4(c, 1.0f));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        world.addBox({lo, hi});
    }
    dangine::log::info("sandbox: {} entities", entities_.size());
    return torchTex_ && barrelTex_ && gemTex_;
}

dangine::GridLighting Entities::lighting(const dangine::GridMap& map) const {
    dangine::GridLighting lit;
    lit.ambient = map.ambient;
    for (const Entity& e : entities_) {
        if (e.type == "torch") {
            lit.lights.push_back({e.position + glm::vec3(0.0f, 1.4f, 0.0f), {1.4f, 0.85f, 0.4f}, 8.5f});
        }
    }
    return lit;
}

void Entities::setLighting(const dangine::GridMap& map, const dangine::GridLighting& lighting, dangine::Renderer& r) {
    for (const ModelInstance& inst : models_) {
        for (dangine::MeshHandle h : inst.meshes) r.destroyMesh(h);
    }
    models_.clear();
    for (const Entity& e : entities_) {
        if (e.type != "chest") continue;
        ModelInstance inst;
        inst.transform = glm::rotate(glm::translate(glm::mat4(1.0f), e.position), glm::radians(e.yawDeg), {0, 1, 0});
        for (std::size_t i = 0; i < chestModel_.parts.size(); ++i) {
            dangine::MeshData mesh = chestModel_.parts[i].mesh;
            dangine::bakeGridLighting(mesh, map, lighting, inst.transform);
            inst.meshes.push_back(r.createMesh(mesh));
            inst.textures.push_back(chestTextures_[i]);
        }
        models_.push_back(std::move(inst));
    }
    light_.clear();
    for (const Entity& e : entities_) {
        light_.push_back(e.type == "torch" ? glm::vec3(1.0f) // the flame is its own light
                                           : dangine::sampleGridLight(map, lighting, e.position + glm::vec3(0, 0.5f, 0)));
    }
}

void Entities::reset() {
    for (Entity& e : entities_) e.active = true;
    gemsTaken_ = 0;
}

int Entities::gemsTotal() const {
    return static_cast<int>(std::count_if(entities_.begin(), entities_.end(), [](const Entity& e) { return e.type == "gem"; }));
}

void Entities::update(const Player& player, Hud& hud) {
    const glm::vec3 feet = player.body().position;
    for (Entity& e : entities_) {
        if (!e.active || e.type != "gem") continue;
        if (std::hypot(feet.x - e.position.x, feet.z - e.position.z) < kPickupRadius && feet.y < 1.0f) {
            e.active = false;
            ++gemsTaken_;
            hud.message(gemsTaken_ == gemsTotal() ? std::format("You take the last gem! ({0}/{0})", gemsTotal())
                                                  : std::format("You pick up a gem. ({}/{})", gemsTaken_, gemsTotal()));
        }
    }
}

void Entities::draw(dangine::Renderer& r, double time) const {
    for (const ModelInstance& inst : models_) {
        for (std::size_t i = 0; i < inst.meshes.size(); ++i) r.drawMesh(inst.meshes[i], inst.textures[i], inst.transform);
    }
    for (std::size_t i = 0; i < entities_.size(); ++i) {
        const Entity& e = entities_[i];
        if (!e.active) continue;
        const double t = time + e.phase;
        const glm::vec4 tint(i < light_.size() ? light_[i] : glm::vec3(1.0f), 1.0f);
        if (e.type == "torch") {
            const int frame = static_cast<int>(t * 8.0) % 4;
            r.drawSprite(torchTex_, e.position, {0.8f, 1.6f}, dangine::spriteFrame(frame, 4), tint);
        } else if (e.type == "barrel") {
            r.drawSprite(barrelTex_, e.position, {1.0f, 1.0f}, {0, 0, 1, 1}, tint);
        } else if (e.type == "gem") {
            const float bob = 0.35f + 0.08f * static_cast<float>(std::sin(t * 3.0));
            const int frame = static_cast<int>(t * 6.0) % 4;
            r.drawSprite(gemTex_, e.position + glm::vec3(0.0f, bob, 0.0f), {0.45f, 0.45f}, dangine::spriteFrame(frame, 4),
                         glm::max(tint, glm::vec4(0.7f))); // gems glint even in the dark
        }
    }
}
