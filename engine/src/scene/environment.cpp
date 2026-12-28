#include <dangine/environment.h>

#include <dangine/core_systems.h>
#include <dangine/scene.h>

#include <glm/geometric.hpp>
#include <nlohmann/json.hpp>

namespace dangine {

namespace {

glm::vec3 vec3Or(const nlohmann::json& j, const char* key, glm::vec3 fallback) {
    if (!j.is_object() || !j.contains(key)) return fallback;
    const nlohmann::json& v = j[key];
    if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number()) return fallback;
    return {v[0].get<float>(), v[1].get<float>(), v[2].get<float>()};
}

nlohmann::ordered_json array(const glm::vec3& v) { return nlohmann::ordered_json::array({v.x, v.y, v.z}); }

} // namespace

Environment readEnvironment(const nlohmann::json& level, const Environment& fallback) {
    Environment env = fallback;
    if (!level.is_object() || !level.contains("environment") || !level["environment"].is_object()) return env;
    const nlohmann::json& e = level["environment"];
    env.light.ambient = vec3Or(e, "ambient", env.light.ambient);
    if (e.contains("sun")) {
        const nlohmann::json& sun = e["sun"];
        const glm::vec3 dir = vec3Or(sun, "direction", env.light.toSun);
        if (glm::dot(dir, dir) > 1e-8f) env.light.toSun = glm::normalize(dir);
        env.light.sunColor = vec3Or(sun, "color", env.light.sunColor);
    }
    if (e.contains("fog") && e["fog"].is_object()) {
        const nlohmann::json& fog = e["fog"];
        env.fog = fog.value("on", env.fog);
        env.fogColor = vec3Or(fog, "color", env.fogColor);
        env.fogStart = fog.value("start", env.fogStart);
        env.fogEnd = fog.value("end", env.fogEnd);
    }
    if (e.contains("sky") && e["sky"].is_object()) {
        const nlohmann::json& sky = e["sky"];
        env.sky = sky.value("on", env.sky);
        env.skyTop = vec3Or(sky, "top", env.skyTop);
        env.skyHorizon = vec3Or(sky, "horizon", env.skyHorizon);
        env.skyBottom = vec3Or(sky, "bottom", env.skyBottom);
    }
    return env;
}

nlohmann::ordered_json environmentJson(const Environment& env) {
    nlohmann::ordered_json e = nlohmann::ordered_json::object();
    e["ambient"] = array(env.light.ambient);
    e["sun"] = {{"direction", array(env.light.toSun)}, {"color", array(env.light.sunColor)}};
    e["fog"] = {{"on", env.fog}, {"color", array(env.fogColor)}, {"start", env.fogStart}, {"end", env.fogEnd}};
    e["sky"] = {{"on", env.sky}, {"top", array(env.skyTop)}, {"horizon", array(env.skyHorizon)}, {"bottom", array(env.skyBottom)}};
    return e;
}

void applyEnvironment(Scene& scene, const Environment& env, bool relight) {
    LevelView& view = scene.world.view;
    view.light = env.light;
    if (env.fog) {
        view.fog.color = env.fogColor;
        view.fog.start = env.fogStart;
        view.fog.end = std::max(env.fogEnd, env.fogStart + 0.01f);
        view.fog.inOrtho = true;
    } else if (view.fog.inOrtho) { // the environment's fog, turned off
        view.fog.start = 1e9f, view.fog.end = 2e9f, view.fog.inOrtho = false;
    }
    if (env.sky) {
        SkySettings sky;
        sky.backdrop = true;
        sky.zenith = env.skyTop;
        sky.horizon = env.skyHorizon;
        sky.ground = env.skyBottom;
        view.sky = sky;
        view.clearColor = env.skyHorizon;
    } else if (view.sky && view.sky->backdrop) { // the environment's backdrop, turned off
        view.sky.reset();
    }
    if (view.environmentLit) { // the entities' light (lightingSystem reads these)
        scene.world.lighting.sunDirection = env.light.toSun;
        scene.world.lighting.sunColor = env.light.sunColor;
        scene.world.map.ambient = env.light.ambient;
        if (relight) lightingSystem(scene);
    }
}

} // namespace dangine
