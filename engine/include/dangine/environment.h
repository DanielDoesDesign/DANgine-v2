#pragma once
// A level's world environment (docs/engine/environment.md): the world light, fog and a sky backdrop,
// kept in the level's JSON as one "environment" object and applied to the scene when the level
// loads (and live, as the studio's World lighting panel edits it).
//
//   "environment": {
//     "ambient": [r, g, b],                                       the light everywhere
//     "sun": {"direction": [x, y, z], "color": [r, g, b]},        toward the sun; its light
//     "fog": {"on": true, "color": [r, g, b], "start": m, "end": m},
//     "sky": {"on": true, "top": [r, g, b], "horizon": [r, g, b], "bottom": [r, g, b]},
//     "cycle": {"on": true, "hour": 10, "dayLength": 600, "nightAmbient": [r, g, b]}
//   }
//
// The day/night cycle: from "hour" (0..24) the clock runs a whole day in dayLength seconds of game
// time (paused, it stops; the studio shows the hour). The values above are the day's; the sun crosses
// from east (6) over the top (12) to west (18), warm near the horizon, a dim moon at night; ambient,
// sky and fog fade to the night's. Lights marked nightOnly come on as the daylight goes.
//
// The light falls on meshes made lit (MeshData::lit: the tile levels'); kinds that bake their light
// into vertex colours keep it. Fog and sky replace a kind's own only when "on". A level without
// the object, or a key of it, gets the game's (LevelFiles::environment, levels.h).
#include <dangine/renderer.h>

#include <glm/vec3.hpp>
#include <nlohmann/json_fwd.hpp>

namespace dangine {

struct Scene;

struct DayNight {
    bool on = false;
    float hour = 10.0f;       // where the clock starts, 0..24
    float dayLength = 600.0f; // seconds of game time a whole day takes
    glm::vec3 nightAmbient{0.07f, 0.09f, 0.18f};
};

struct Environment {
    WorldLight light{glm::vec3(1.0f), glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)}; // neutral: lit meshes as their colours
    bool fog = false;
    glm::vec3 fogColor{0.6f, 0.7f, 0.8f};
    float fogStart = 40.0f, fogEnd = 120.0f; // metres from the camera (an orthographic one: along its view)
    bool sky = false;
    glm::vec3 skyTop{0.35f, 0.5f, 0.75f}, skyHorizon{0.66f, 0.67f, 0.69f}, skyBottom{0.35f, 0.38f, 0.4f};
    DayNight cycle;
};

// The environment at `hour` of the cycle (the day's values are `day`'s); daylight 0 (night) .. 1 (day).
Environment environmentAt(const Environment& day, float hour, float* daylight = nullptr);
// The cycle's clock: called with the game's time each drawn frame (drawLevel), it moves the hour and
// shows the environment for it. Nothing without a cycle.
void runDayNight(Scene& scene, double time);

// The level's "environment" over `fallback` (each key it has replaces the fallback's).
Environment readEnvironment(const nlohmann::json& level, const Environment& fallback);
nlohmann::ordered_json environmentJson(const Environment& env);
// Into the scene: the world light always; fog and the sky backdrop as they are on (off: none). For a
// kind whose light is the environment's (LevelView::environmentLit), the entities' sun and ambient
// too, and with `relight` their light worked out again (lightingSystem: static sprites, models).
void applyEnvironment(Scene& scene, const Environment& env, bool relight = false);
// Shows `env` without making it the level's (the cycle's hour, each frame): the view and the entities' sun.
void showEnvironment(Scene& scene, const Environment& env);

} // namespace dangine
