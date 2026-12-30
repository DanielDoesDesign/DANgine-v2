#include "scene/model_standin.h"

#include <dangine/cvar.h>
#include <dangine/debug_draw.h>
#include <dangine/devtools.h>
#include <dangine/math.h>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace dangine {

namespace {

enum class Mode : int { None = -1, Sheet = 0, Live = 1 };

// Per model: how it was drawn, since when, and its live picture.
struct StandIn {
    Mode mode = Mode::None;
    double switchedAt = -1.0;
    TextureHandle live = 0;
    int liveSize = 0; // texels a side
};

struct State {
    std::unordered_map<EntityId, StandIn> models;
    std::unordered_set<EntityId> seen; // drawn this frame
    Renderer* owner = nullptr;
    CVar* tilt = nullptr;
    CVar* debug = nullptr;
    int sheet = 0, live = 0;         // this frame so far
    int lastSheet = 0, lastLive = 0; // the last frame's (the watches)
    double clock = 0.0;              // renderSystem's time, seconds (the tag's flash)
};

State& st() {
    static State s;
    if (!s.tilt) {
        s.tilt = cvars().add("r_standin_tilt", "10", "smooth models (ModelVisual::smooth): degrees of pitch or roll past which the baked sheet gives way to the live picture");
        s.debug = cvars().add("r_standin_debug", "0", "1: a tag over each smooth model: green SHEET (its baked sheet), orange LIVE (rendered live); white just after it switched");
        watch("r_standin_sheet", [] { return static_cast<double>(st().lastSheet); }, "smooth models drawn from their baked sheet last frame");
        watch("r_standin_live", [] { return static_cast<double>(st().lastLive); }, "smooth models rendered live last frame (tilted, the camera off the sheet's pitch, or no sheet)");
    }
    return s;
}

// The sheet's direction for a model facing `yaw` seen by a camera looking along `cameraYaw` (radians):
// 0 up (its back to the camera), clockwise; as sprites8::pickDir8.
int pickDir8(float yaw, float cameraYaw) {
    const float screen = -glm::degrees(math::wrapAngle(yaw - cameraYaw)); // clockwise on screen
    const int k = static_cast<int>(std::floor(screen / 45.0f + 0.5f));
    return ((k % 8) + 8) % 8;
}

// The model's middle and reach in the world (its bounds, turned and scaled as drawn).
void worldBounds(const ModelVisual& m, const glm::mat4& mm, glm::vec3& centre, float& radius) {
    const glm::vec3 lo = m.model->obj.boundsMin, hi = m.model->obj.boundsMax;
    centre = glm::vec3(mm * glm::vec4((lo + hi) * 0.5f, 1.0f));
    const float scale = std::max({glm::length(glm::vec3(mm[0])), glm::length(glm::vec3(mm[1])), glm::length(glm::vec3(mm[2]))});
    radius = std::max(glm::length(hi - lo) * 0.5f * scale, 0.05f);
}

} // namespace

void beginModelStandIns(Renderer& r, double time) {
    State& s = st();
    s.lastSheet = s.sheet, s.lastLive = s.live;
    s.sheet = s.live = 0;
    s.clock = time;
    if (s.owner != &r) s.models.clear(), s.owner = &r; // another renderer: its textures are not ours
    for (auto it = s.models.begin(); it != s.models.end();) {
        if (!s.seen.contains(it->first)) {
            if (it->second.live) r.destroyTexture(it->second.live);
            it = s.models.erase(it);
        } else {
            ++it;
        }
    }
    s.seen.clear();
}

bool drawModelSmooth(Scene& scene, Renderer& r, EntityId e, const ModelVisual& m, const Transform& shown, const glm::vec4& tint,
                     bool moving, const std::function<void(const glm::mat4&)>& drawModel) {
    if (!scene.drawSnap || !m.model) return false; // no pixel camera: nothing to glide over
    State& s = st();
    const Camera& cam = scene.drawnCamera;
    const float limit = s.tilt ? s.tilt->asFloat() : 10.0f;
    const bool upright = std::abs(shown.pitchDeg) <= limit && std::abs(shown.rollDeg) <= limit;
    const bool atSheetPitch = cam.ortho && std::abs(glm::degrees(cam.pitch) - m.standIn.cameraPitchDeg) <= 1.0f;
    const Mode mode = m.standIn.texture && upright && atSheetPitch ? Mode::Sheet : Mode::Live;
    StandIn& me = s.models[e];
    s.seen.insert(e);
    if (me.mode != mode) me.switchedAt = me.mode == Mode::None ? -1.0 : s.clock, me.mode = mode;

    SpriteStyle style;
    style.facing = SpriteFacing::Camera; // the sheets' and the live picture's plane: the camera's
    style.smooth = true;
    glm::vec3 tagAt = shown.position;
    if (mode == Mode::Sheet) {
        ++s.sheet;
        const glm::vec3 at = moving ? shown.position : scene.drawSnap(shown.position);
        style.lift = m.standIn.lift;
        r.sprites().drawSprite(m.standIn.texture, at, m.standIn.size, m.standIn.uv[static_cast<std::size_t>(pickDir8(glm::radians(shown.yawDeg), cam.yaw))],
                               tint, style);
        tagAt.y += m.standIn.size.y + m.standIn.lift;
    } else {
        ++s.live;
        // The picture: a square round the model at the world's texel size, from the camera's angle.
        const glm::mat4 mm = modelMatrix(shown);
        glm::vec3 centre;
        float radius = 0.0f;
        worldBounds(m, mm, centre, radius);
        const float texel = cam.ortho ? cam.orthoHeight / static_cast<float>(std::max(r.targetHeight(), 1)) : 1.0f / 64.0f;
        const int side = std::clamp(static_cast<int>(std::ceil(radius * 2.0f / texel)) + 2, 8, 512);
        if (side != me.liveSize || !me.live) {
            if (me.live) r.destroyTexture(me.live);
            me.live = r.createSubViewport(side, side), me.liveSize = side;
        }
        const float metres = static_cast<float>(side) * texel;
        Camera pc = cam;
        pc.ortho = true;
        pc.orthoHeight = metres;
        pc.position = centre - pc.forward() * (radius + 5.0f);
        pc.nearPlane = 0.1f, pc.farPlane = radius * 2.0f + 10.0f;
        if (me.live && r.beginSubViewport(me.live, {0.0f, 0.0f, 0.0f, 0.0f})) {
            r.setCamera(pc);
            r.setFog({});
            drawModel(mm);
            r.endSubViewport();
        }
        // Centred on the model's middle (the quad stands on its bottom edge: lift it down by half).
        const glm::vec3 at = moving ? centre : scene.drawSnap(centre);
        style.lift = -metres * 0.5f;
        if (me.live) r.sprites().drawSprite(me.live, at, glm::vec2(metres), {0.0f, 1.0f, 1.0f, 0.0f}, glm::vec4(1.0f), style);
        tagAt = centre + glm::vec3(0.0f, radius, 0.0f);
    }
    if (s.debug && s.debug->asBool()) {
        const bool fresh = me.switchedAt >= 0.0 && s.clock - me.switchedAt < 0.5;
        const glm::vec4 colour = fresh ? glm::vec4(1.0f) : mode == Mode::Sheet ? glm::vec4(0.25f, 0.9f, 0.3f, 1.0f) : glm::vec4(1.0f, 0.55f, 0.1f, 1.0f);
        debug::badge(tagAt + glm::vec3(0.0f, 0.3f, 0.0f), {colour}, mode == Mode::Sheet ? "SHEET" : "LIVE");
    }
    return true;
}

} // namespace dangine
