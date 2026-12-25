#include <dangine/core_systems.h>

#include <dangine/components.h>
#include <dangine/grid_map.h>

#include <glm/gtc/matrix_transform.hpp>

namespace dangine {

glm::mat4 modelMatrix(const Transform& t) {
    glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0});
    if (t.pitchDeg != 0.0f) m = glm::rotate(m, glm::radians(t.pitchDeg), {1, 0, 0});
    if (t.rollDeg != 0.0f) m = glm::rotate(m, glm::radians(t.rollDeg), {0, 0, 1});
    return glm::scale(m, t.scale);
}

void lightingSystem(Scene& scene) {
    auto& reg = scene.registry;
    const glm::vec3 sunDirection = scene.world.lighting.sunDirection, sunColor = scene.world.lighting.sunColor; // set by the level
    scene.world.lighting = {};
    scene.world.lighting.ambient = scene.world.map.ambient;
    scene.world.lighting.sunDirection = sunDirection;
    scene.world.lighting.sunColor = sunColor;
    reg.each<LightSource, Transform>([&](Entity, LightSource& l, Transform& t) {
        scene.world.lighting.lights.push_back({t.position + glm::vec3(0.0f, l.height, 0.0f), l.color, l.radius});
    });
    // Static sprites: one light sample each.
    reg.each<SpriteVisual, Transform>([&](Entity e, SpriteVisual& s, Transform& t) {
        if (reg.has<Body>(e)) return;
        const glm::vec3 light =
            s.fullbright ? glm::vec3(1.0f) : sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        reg.add<LitTint>(e, {light});
    });
    // Static models: bake a lit copy per instance.
    reg.each<ModelVisual, Transform>([&](Entity e, ModelVisual& m, Transform& t) {
        if (reg.has<Body>(e) || !m.model) return;
        for (MeshHandle h : m.baked) scene.renderer->destroyMesh(h);
        m.baked.clear();
        for (const ModelPart& part : m.model->obj.parts) {
            MeshData mesh = part.mesh;
            bakeGridLighting(mesh, scene.world.map, scene.world.lighting, modelMatrix(t));
            m.baked.push_back(scene.renderer->createMesh(mesh));
        }
    });
}

} // namespace dangine
