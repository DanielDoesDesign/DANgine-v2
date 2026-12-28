#include <dangine/environment.h>

#include <dangine/core_systems.h>
#include <dangine/scene.h>

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <cmath>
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
    if (e.contains("cycle") && e["cycle"].is_object()) {
        const nlohmann::json& c = e["cycle"];
        env.cycle.on = c.value("on", env.cycle.on);
        env.cycle.hour = c.value("hour", env.cycle.hour);
        env.cycle.dayLength = std::max(1.0f, c.value("dayLength", env.cycle.dayLength));
        env.cycle.nightAmbient = vec3Or(c, "nightAmbient", env.cycle.nightAmbient);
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
    e["cycle"] = {{"on", env.cycle.on}, {"hour", env.cycle.hour}, {"dayLength", env.cycle.dayLength}, {"nightAmbient", array(env.cycle.nightAmbient)}};
    return e;
}

Environment environmentAt(const Environment& day, float hour, float* daylight) {
    constexpr float kPi = 3.14159265f;
    Environment env = day;
    const float a = (hour - 6.0f) / 12.0f * kPi; // 0 at sunrise, pi/2 at noon, pi at sunset
    const float height = std::sin(a);
    const float dayF = glm::smoothstep(-0.12f, 0.22f, height);          // daylight
    const float duskF = (1.0f - glm::smoothstep(0.0f, 0.4f, std::abs(height))) * glm::smoothstep(-0.25f, 0.0f, height); // the low sun's glow
    const glm::vec3 warm(1.0f, 0.55f, 0.3f), duskSky(0.95f, 0.55f, 0.35f);
    // The sun's path: east (+x) to west (-x), leaning toward the day's own sun (its bearing south or north).
    const glm::vec3 lean = glm::normalize(glm::vec3(0.0f, 0.0f, day.light.toSun.z == 0.0f ? -0.3f : day.light.toSun.z));
    const glm::vec3 sun = glm::normalize(glm::vec3(std::cos(a), std::max(height, -1.0f), 0.0f) + lean * 0.35f);
    if (height > -0.05f) {
        env.light.toSun = glm::normalize(glm::vec3(sun.x, std::max(sun.y, 0.05f), sun.z));
        env.light.sunColor = day.light.sunColor * dayF * glm::mix(glm::vec3(1.0f), warm, duskF);
    } else { // the moon, opposite
        env.light.toSun = glm::normalize(glm::vec3(-sun.x, std::max(-sun.y, 0.05f), sun.z));
        env.light.sunColor = glm::vec3(0.1f, 0.12f, 0.2f) * glm::smoothstep(0.0f, 0.3f, -height);
    }
    env.light.ambient = glm::mix(day.cycle.nightAmbient, day.light.ambient, dayF) + warm * duskF * 0.12f;
    const glm::vec3 nightTop(0.02f, 0.03f, 0.08f), nightHorizon(0.06f, 0.07f, 0.14f), nightBottom(0.03f, 0.03f, 0.06f);
    env.skyTop = glm::mix(nightTop, day.skyTop, dayF);
    env.skyHorizon = glm::mix(glm::mix(nightHorizon, day.skyHorizon, dayF), duskSky, duskF * 0.7f);
    env.skyBottom = glm::mix(nightBottom, day.skyBottom, dayF);
    env.fogColor = glm::mix(glm::mix(nightHorizon, day.fogColor, dayF), duskSky, duskF * 0.4f);
    if (daylight) *daylight = dayF;
    return env;
}

void runDayNight(Scene& scene, double time) {
    World& w = scene.world;
    if (!w.environment.cycle.on) return void(w.daylight = 1.0f);
    if (w.cycleTime >= 0.0 && time > w.cycleTime) // the game's clock moved: so does the day's
        w.hour = std::fmod(w.hour + static_cast<float>(time - w.cycleTime) * 24.0f / w.environment.cycle.dayLength, 24.0f);
    w.cycleTime = time;
    showEnvironment(scene, environmentAt(w.environment, w.hour, &w.daylight));
}

void applyEnvironment(Scene& scene, const Environment& env, bool relight) {
    scene.world.environment = env;
    scene.world.hour = env.cycle.hour;
    scene.world.cycleTime = -1.0;
    scene.world.daylight = 1.0f;
    if (env.cycle.on) {
        showEnvironment(scene, environmentAt(env, env.cycle.hour, &scene.world.daylight));
        if (relight && scene.world.view.environmentLit) lightingSystem(scene);
        return;
    }
    showEnvironment(scene, env);
    if (relight && scene.world.view.environmentLit) lightingSystem(scene);
}

void showEnvironment(Scene& scene, const Environment& env) {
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
    if (view.environmentLit) { // the entities' light (lightingSystem reads these; moving ones each frame)
        scene.world.lighting.sunDirection = env.light.toSun;
        scene.world.lighting.sunColor = env.light.sunColor;
        scene.world.lighting.ambient = env.light.ambient;
        scene.world.map.ambient = env.light.ambient;
    }
}

} // namespace dangine
