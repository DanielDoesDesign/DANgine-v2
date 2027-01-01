#include <dangine/core_systems.h>
#include "render/debug_target.h"
#include "scene/model_standin.h"
#include <dangine/profiler.h>
#include <dangine/render/stages.h>

#include <dangine/camera/active_camera.h>
#include <dangine/camera/view_ray.h>
#include <dangine/app.h>
#include <dangine/audio.h>
#include <dangine/components.h>
#include <dangine/cvar.h>
#include <dangine/area_cull.h>
#include <dangine/collision.h>
#include <dangine/frustum.h>
#include <dangine/grid_map.h>
#include <dangine/player.h>
#include <dangine/rigs.h>

#include <dangine/scene_node.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <dangine/light_prefabs.h>
#include <dangine/math.h>

#include <cmath>
#include <utility>
#include <vector>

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
    auto lineOfSight = std::move(scene.world.lighting.lineOfSight);                                             // likewise
    scene.world.lighting = {};
    scene.world.lighting.lineOfSight = std::move(lineOfSight);
    scene.world.lighting.ambient = scene.world.map.ambient;
    scene.world.lighting.sunDirection = sunDirection;
    scene.world.lighting.sunColor = sunColor;
    reg.each<LightSource, Transform>([&](EntityId, LightSource& l, Transform& t) {
        scene.world.lighting.lights.push_back({t.position + glm::vec3(0.0f, l.height, 0.0f), l.color, l.radius});
    });
    // Static sprites: one light sample each.
    reg.each<SpriteVisual, Transform>([&](EntityId e, SpriteVisual& s, Transform& t) {
        if (reg.has<Body>(e)) return;
        const glm::vec3 light =
            s.fullbright ? glm::vec3(1.0f) : sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        reg.add<LitTint>(e, {light});
    });
    // Static models: bake a lit copy per instance. Not on a child (its Transform is its parent's
    // space, and it moves with it), nor where the environment lights the level (the renderer does).
    reg.each<ModelVisual, Transform>([&](EntityId e, ModelVisual& m, Transform& t) {
        if (reg.has<Body>(e) || !m.model) return;
        for (MeshHandle h : m.baked) scene.renderer->destroyMesh(h);
        m.baked.clear();
        const SceneNode* node = reg.get<SceneNode>(e);
        if (scene.world.view.environmentLit || (node && node->parent != kNoEntity)) return;
        for (const ModelPart& part : m.model->obj.parts) {
            MeshData mesh = part.mesh;
            bakeGridLighting(mesh, scene.world.map, scene.world.lighting, modelMatrix(t));
            m.baked.push_back(scene.renderer->createMesh(mesh));
        }
    });
}

void poseSnapshotSystem(Scene& scene) {
    Registry& reg = scene.registry;
    // Everything that keeps a PrevPose (movers, cameras moved in ticks); a Body gets one.
    reg.each<PrevPose, Transform>([&](EntityId, PrevPose& p, Transform& t) { p = {t.position, t.yawDeg}; });
    std::vector<EntityId> fresh;
    reg.each<Body, Transform>([&](EntityId e, Body&, Transform&) {
        if (!reg.has<PrevPose>(e)) fresh.push_back(e);
    });
    for (const EntityId e : fresh) { // not inside each(): adding a component may move the storage
        const Transform& t = *reg.get<Transform>(e);
        reg.add<PrevPose>(e, {t.position, t.yawDeg});
    }
}

namespace {
// The local Transform blended from its PrevPose.
Transform shownLocal(const Registry& reg, EntityId e, const Transform& t) {
    const PrevPose* p = reg.get<PrevPose>(e);
    if (!p) return t;
    const float a = frameAlpha();
    Transform shown = t;
    shown.position = glm::mix(p->position, t.position, a);
    const float turn = std::remainder(t.yawDeg - p->yawDeg, 360.0f); // the short way round
    shown.yawDeg = t.yawDeg - turn * (1.0f - a);
    return shown;
}

// The world matrix as drawn: every level of the parent chain blended (scene_node.h).
glm::mat4 shownWorld(const Registry& reg, EntityId e) {
    const Transform* t = reg.get<Transform>(e);
    const glm::mat4 local = t ? modelMatrix(shownLocal(reg, e, *t)) : glm::mat4(1.0f);
    const SceneNode* n = reg.get<SceneNode>(e);
    return n && n->parent != kNoEntity ? shownWorld(reg, n->parent) * local : local;
}
} // namespace

Transform shownTransform(const Registry& reg, EntityId e, const Transform& t) {
    const SceneNode* n = reg.get<SceneNode>(e);
    if (!n || n->parent == kNoEntity) return shownLocal(reg, e, t);
    return poseFromMatrix(shownWorld(reg, n->parent) * modelMatrix(shownLocal(reg, e, t)));
}

void playerSyncSystem(Scene& scene) {
    if (Transform* t = scene.player ? scene.registry.get<Transform>(scene.playerEntity) : nullptr) {
        t->position = scene.player->body().position;
        t->yawDeg = glm::degrees(scene.player->camera().yaw);
    }
}

void bodySystem(Scene& scene, float dt) {
    scene.registry.each<Body, Transform>([&](EntityId e, Body& body, Transform& t) {
        if (scene.registry.has<Asleep>(e)) return; // far away: it holds still (sleep.h)
        body.controller.update(scene.world.collision, body.input, dt, body.settings);
        // Bodies and the player are Jolt characters: they block each other (no push-apart needed).
        t.position = body.controller.position;
        if (const Squash* sq = scene.registry.get<Squash>(e)) {
            const float stretch = std::clamp(1.0f + body.controller.velocity.y * sq->amount, 0.75f, 1.3f);
            t.scale = {1.0f / std::sqrt(stretch), stretch, 1.0f / std::sqrt(stretch)};
        }
    });
}

void audioListenerSystem(Scene& scene) {
    const Camera& camera = scene.drawnCamera;
    glm::vec3 at = camera.position, forward = camera.forward(), up = camera.up();
    EntityId ear = kNoEntity;
    scene.registry.each<AudioListener>([&](EntityId e, AudioListener&) {
        if (ear == kNoEntity) ear = e;
    });
    if (ear != kNoEntity) {
        const glm::mat4 world = worldTransform(scene, ear);
        at = glm::vec3(world[3]);
        if (!scene.registry.get<AudioListener>(ear)->cameraFacing) { // the entity's own turn: its -Z ahead, +Y up
            forward = glm::normalize(-glm::vec3(world[2]));
            up = glm::normalize(glm::vec3(world[1]));
        }
    }
    audio().setListener(at, forward, up);
}

void portalSystem(Scene& scene, float dt) {
    const Transform* pt = scene.registry.get<Transform>(scene.playerEntity);
    if (!pt || scene.travel || (scene.player && scene.player->noclip())) return;
    const glm::vec3 feet = pt->position + glm::vec3(0.0f, 0.1f, 0.0f);
    scene.registry.each<Sealed>([&](EntityId, Sealed& s) { s.cooldown = std::max(0.0f, s.cooldown - dt); });
    scene.registry.each<Portal>([&](EntityId e, Portal& p) {
        if (scene.travel) return;
        const auto& b = p.trigger;
        if (feet.x > b.min.x && feet.x < b.max.x && feet.y > b.min.y && feet.y < b.max.y && feet.z > b.min.z &&
            feet.z < b.max.z) {
            if (Sealed* seal = scene.registry.get<Sealed>(e); seal && !scene.flags.contains(seal->flag)) {
                if (seal->cooldown <= 0.0f && scene.say) scene.say(seal->message);
                seal->cooldown = 4.0f;
                return;
            }
            scene.travel = Travel{p.level, p.spawn, p.message};
        }
    });
}

void flash(Scene& scene, EntityId e, float seconds) {
    if (Flash* f = scene.registry.get<Flash>(e)) f->time = seconds;
    else scene.registry.add<Flash>(e, {seconds});
}

void flashSystem(Scene& scene, float dt) {
    scene.registry.each<Flash>([&](EntityId, Flash& f) { f.time = std::max(0.0f, f.time - dt); });
}

namespace {

// A 16 x 16 black disc for blob shadows: solid inside, an ordered (Bayer) dither thinning out to
// its rim, so it needs no blending (the sprite cut-out) and reads as pixel art.
TextureHandle blobShadowTexture(Renderer& r) {
    static Renderer* owner = nullptr;
    static TextureHandle texture = 0;
    if (owner == &r && texture) return texture;
    constexpr int n = 16;
    static const int bayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    std::vector<std::uint8_t> rgba(n * n * 4, 0);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) / n * 2.0f - 1.0f, dy = (static_cast<float>(y) + 0.5f) / n * 2.0f - 1.0f;
            const float d = std::sqrt(dx * dx + dy * dy);
            const float cover = std::clamp((1.0f - d) / 0.45f, 0.0f, 1.0f); // 1 inside 55% of the radius, 0 at the rim
            const bool on = cover * 16.0f > static_cast<float>(bayer[y & 3][x & 3]) + 0.5f;
            rgba[static_cast<std::size_t>((y * n + x) * 4 + 3)] = on ? 255 : 0;
        }
    owner = &r;
    texture = r.createTexture(n, n, rgba.data());
    return texture;
}

// Moving between the last two ticks: its own PrevPose, or the nearest parent's (a torso rides its
// agent). A smooth sprite (B2) is drawn where it is while moving and on the texels at rest (the
// frame it stops it snaps: SpriteStyle::smooth). Nothing keeping a PrevPose never moves: at rest.
bool movingNow(const Registry& reg, EntityId e) {
    for (EntityId up = e; up != kNoEntity;) {
        if (const PrevPose* p = reg.get<PrevPose>(up)) {
            const Transform* t = reg.get<Transform>(up);
            return t && glm::distance(p->position, t->position) > 1e-4f;
        }
        const SceneNode* n = reg.get<SceneNode>(up);
        up = n ? n->parent : kNoEntity;
    }
    return false;
}

} // namespace

template <typename Culled>
static void drawBlobShadowsImpl(Scene& scene, Renderer& r, const Culled& culled) {
    TextureHandle texture = 0;
    scene.registry.each<BlobShadow, Transform>([&](EntityId e, BlobShadow& b, Transform& now) {
        if (culled(e)) return;
        const Transform t = shownTransform(scene.registry, e, now);
        RayHit hit;
        const glm::vec3 from = t.position + glm::vec3(0.0f, 0.25f, 0.0f);
        if (!scene.world.collision.raycast(from, {0.0f, -1.0f, 0.0f}, b.drop + 0.25f, hit)) return;
        if (!texture) texture = blobShadowTexture(r);
        SpriteStyle style{SpriteFacing::Ground, 0.03f, 0.0f, 0.0f, hit.normal};
        const SpriteVisual* sv = scene.registry.get<SpriteVisual>(e); // an actor's shadow goes with it
        style.smooth = sv && sv->smooth;
        style.tracked = style.smooth && e == scene.playerEntity;
        const bool smooth = style.smooth && movingNow(scene.registry, e);
        r.sprites().drawSprite(texture, scene.drawSnap && !smooth ? scene.drawSnap(hit.point) : hit.point, glm::vec2(b.radius * 2.0f), {0.0f, 0.0f, 1.0f, 1.0f},
                     glm::vec4(0.0f, 0.0f, 0.0f, 1.0f), style);
    });
}

glm::vec3 markTint(glm::vec3 c, bool selected, bool hovered, double time) {
    if (selected) c = glm::mix(c, glm::vec3(1.0f, 0.8f, 0.3f), 0.5f) * 1.8f;
    if (hovered) c = c * 1.6f + glm::vec3(0.12f + 0.06f * static_cast<float>(std::sin(time * 5.0)));
    return (selected || hovered) ? glm::min(c, glm::vec3(2.0f)) : c;
}

void renderSystem(Scene& scene, Renderer& r, double time, const AreaCull* cull) {
    // The level's light is its environment's (tile levels): models and primitives take the sun on their
    // faces from the renderer, as the tiles do, not one light sample as a flat tint.
    const bool envLit = scene.world.view.environmentLit;
    { // The lights the haze glows around: the nearest few to the eye.
        const glm::vec3 eye = activeCamera(scene).position;
        std::vector<std::pair<float, ScatterLight>> near;
        scene.registry.each<LightSource, Transform>([&](EntityId e, LightSource& l, Transform&) {
            const glm::vec3 p = worldPosition(scene, e) + glm::vec3(0.0f, l.height, 0.0f);
            const float d = glm::length(p - eye);
            if (d < 40.0f) near.push_back({d, {p, l.radius * 0.45f, l.color}});
        });
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<ScatterLight> lights;
        for (const auto& [d, l] : near) {
            if (static_cast<int>(lights.size()) == kMaxScatterLights) break;
            lights.push_back(l);
        }
        r.setScatterLights(lights);
    }
    auto& reg = scene.registry;
    const auto hurt = [&](EntityId e, glm::vec3 c) {
        if (const Tint* tint = reg.get<Tint>(e)) c *= tint->color;
        return (scene.flashRed && scene.flashRed(reg, e)) ? glm::vec3(1.6f, 0.4f, 0.4f) : c;
    };
    const auto mark = [&](EntityId e, glm::vec3 c) { return markTint(c, e == scene.selectedEntity, e == scene.highlight, time); };
    const auto culled = [&](EntityId e) { // in an area the camera cannot see (area_cull.h), or Hidden (the game's or the view's)
        for (EntityId up = e; up != kNoEntity;) {
            if (reg.has<Hidden>(up) || reg.has<ViewHidden>(up)) return true;
            const SceneNode* n = reg.get<SceneNode>(up);
            up = n ? n->parent : kNoEntity;
        }
        const InArea* in = cull ? reg.get<InArea>(e) : nullptr;
        return in && !cull->shows(in->area);
    };
    reg.each<SpriteVisual, Transform>([&](EntityId e, SpriteVisual& s, Transform& now) {
        if (culled(e)) return;
        const Transform t = shownTransform(reg, e, now);
        const LitTint* lit = reg.get<LitTint>(e);
        glm::vec3 light = lit ? lit->light : glm::vec3(1.0f);
        light = glm::max(light, glm::vec3(s.minLight));
        const double at = time + s.phase + static_cast<double>(e) * 0.37;
        const int frame = s.frames > 1 ? static_cast<int>(at * s.fps) % s.frames : 0;
        const float bob = s.bob * static_cast<float>(std::sin(at * 3.0));
        const Flash* fl = reg.get<Flash>(e);
        SpriteStyle style{s.facing, s.depthOffset, s.lift, (fl && fl->time > 0.0f) ? 1.0f : 0.0f};
        style.smooth = s.smooth;
        // The player and what rides it (its torso): the renderer reports where they land (tests).
        style.tracked = s.smooth && (e == scene.playerEntity || [&] {
            const SceneNode* n = reg.get<SceneNode>(e);
            return n && n->parent == scene.playerEntity;
        }());
        glm::vec3 at3 = t.position + glm::vec3(0, bob, 0);
        // On the smooth sprites stage: where it is while moving (smooth), on the texels at rest (the frame it stops).
        if (scene.drawSnap && !(s.smooth && movingNow(reg, e))) at3 = scene.drawSnap(at3);
        const glm::vec4 tint(mark(e, hurt(e, light)), 1.0f);
        r.sprites().drawSprite(s.texture, at3, s.size, s.uvRect.z > s.uvRect.x ? s.uvRect : spriteFrame(frame, s.frames), tint, style);
        if (s.overlay) { // the second layer, a hair nearer the camera so it wins on the same quad
            style.depthOffset += 0.01f;
            r.sprites().drawSprite(s.overlay, at3, s.size, s.overlayUv, tint, style);
        }
    });
    drawBlobShadowsImpl(scene, r, culled);
    beginModelStandIns(r, time);
    reg.each<ModelVisual, Transform>([&](EntityId e, ModelVisual& m, Transform& now) {
        if (!m.model || culled(e)) return;
        const Transform t = shownTransform(reg, e, now);
        Transform shown = t;
        if (m.lift != 0.0f || m.bob != 0.0f || m.spin != 0.0f) {
            const double at = time + static_cast<double>(e) * 0.37;
            shown.position.y += m.lift + m.bob * static_cast<float>(std::sin(at * 3.0));
            shown.yawDeg += static_cast<float>(std::fmod(at * m.spin, 360.0));
        }
        // On the texels as sprites are (drawSnap: the camera's texel grid, right and up): its shape holds
        // between whole-texel steps instead of re-rasterising every frame. Drawn there only; the entity
        // keeps its true position. A smooth model while it moves glides instead (its own stage).
        if (scene.drawSnap && !(m.smooth && movingNow(reg, e))) shown.position = scene.drawSnap(shown.position);
        // Moving model: light sampled where it stands now.
        const glm::vec3 light =
            sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        const glm::vec4 tint(mark(e, hurt(e, light) * m.tint), 1.0f);
        const auto drawModel = [&](const glm::mat4& mm) {
            if (!m.baked.empty()) {
                const glm::vec4 bakedTint(mark(e, m.tint), 1.0f);
                for (std::size_t i = 0; i < m.baked.size(); ++i) r.world().drawMesh(m.baked[i], m.model->textures[i], mm, bakedTint);
                return;
            }
            if (envLit && m.model->litMeshes.size() == m.model->meshes.size()) { // the renderer lights it: sun, ambient, lamps
                const glm::vec4 litTint(mark(e, hurt(e, m.tint)), 1.0f);
                for (std::size_t i = 0; i < m.model->litMeshes.size(); ++i) r.world().drawMeshLit(m.model->litMeshes[i], m.model->textures[i], mm, litTint);
                return;
            }
            for (std::size_t i = 0; i < m.model->meshes.size(); ++i) r.world().drawMesh(m.model->meshes[i], m.model->textures[i], mm, tint);
        };
        // A smooth model (vehicles): a sprite on the smooth sprites stage, its baked sheet or a live picture.
        if (m.smooth && drawModelSmooth(scene, r, e, m, shown, tint, movingNow(reg, e), drawModel)) return;
        drawModel(modelMatrix(shown));
    });
    // Draw3D (primitives.h): one flat colour on a white texel, lit like moving models.
    static Renderer* whiteFor = nullptr;
    static TextureHandle white = 0;
    if (whiteFor != &r) {
        const std::uint8_t px[4] = {255, 255, 255, 255};
        white = r.createTexture(1, 1, px);
        whiteFor = &r;
    }
    reg.each<Draw3D, Transform>([&](EntityId e, Draw3D& d, Transform& now) {
        if (!d.mesh || culled(e)) return;
        const Transform t = shownTransform(reg, e, now);
        if (d.opacity < 1.0f) {
            if (d.opacity <= 0.0f) return;
            if (envLit && d.litMesh)
                return r.world().drawMeshBlended(d.litMesh, white, modelMatrix(t), glm::vec4(mark(e, hurt(e, d.colour)), 1.0f), d.opacity, true);
            const glm::vec3 light = sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
            return r.world().drawMeshBlended(d.mesh, white, modelMatrix(t), glm::vec4(mark(e, hurt(e, light * d.colour)), 1.0f), d.opacity);
        }
        if (envLit && d.litMesh)
            return r.world().drawMeshLit(d.litMesh, white, modelMatrix(t), glm::vec4(mark(e, hurt(e, d.colour)), 1.0f), d.coverage);
        const glm::vec3 light = sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        r.world().drawMeshDithered(d.mesh, white, modelMatrix(t), glm::vec4(mark(e, hurt(e, light * d.colour)), 1.0f), d.coverage);
    });
    // Rigs (rigs.h): posed by their Animator, lit like moving models.
    reg.each<RigVisual, Transform>([&](EntityId e, RigVisual& v, Transform& now) {
        if (!v.rig || culled(e)) return;
        const Transform t = shownTransform(reg, e, now);
        const glm::vec3 light = sampleGridLight(scene.world.map, scene.world.lighting, t.position + glm::vec3(0, 0.5f, 0));
        drawRig(r, *v.rig, reg.get<Animator>(e), modelMatrix(t), glm::vec4(mark(e, hurt(e, light) * v.tint), 1.0f));
    });
}

namespace {

// r_show_collision: the Jolt shapes within kCollisionReach of the camera, as lines. Rebuilt when the
// camera has moved a metre, the colliders change, or now and then (terrain tiles stream in and out).
struct CollisionLines {
    Renderer* renderer = nullptr;
    const CollisionWorld* world = nullptr;
    glm::vec3 centre{0.0f};
    std::size_t colliders = 0;
    int age = 0;
    MeshHandle solid{}, ground{};
    bool hasSolid = false, hasGround = false;
};
constexpr float kCollisionReach = 20.0f;
constexpr int kCollisionRefreshFrames = 30;

void drawCollisionView(Scene& scene, Renderer& r, const Camera& camera) {
    static CollisionLines m;
    const CollisionWorld& world = scene.world.collision;
    const glm::vec3 eye = camera.position;
    const bool stale = m.renderer != &r || m.world != &world || world.colliderCount() != m.colliders ||
                       glm::distance(eye, m.centre) > 1.0f || ++m.age >= kCollisionRefreshFrames;
    if (stale) {
        if (m.renderer == &r) {
            if (m.hasSolid) r.destroyMesh(m.solid);
            if (m.hasGround) r.destroyMesh(m.ground);
        }
        m.hasSolid = m.hasGround = false;
        std::vector<glm::vec3> corners;
        std::vector<bool> terrain;
        world.debugTriangles({eye - glm::vec3(kCollisionReach), eye + glm::vec3(kCollisionReach)}, corners, terrain);
        MeshData data[2];
        for (std::size_t t = 0; t < terrain.size(); ++t) {
            MeshData& d = data[terrain[t] ? 1 : 0];
            for (int e = 0; e < 3; ++e) {
                for (const glm::vec3& p : {corners[t * 3 + e], corners[t * 3 + (e + 1) % 3]}) {
                    d.indices.push_back(static_cast<std::uint32_t>(d.vertices.size()));
                    d.vertices.push_back({p, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec2(0.0f)});
                }
            }
        }
        data[0].lines = data[1].lines = true;
        if (!data[0].vertices.empty()) { m.solid = r.createMesh(data[0]); m.hasSolid = true; }
        if (!data[1].vertices.empty()) { m.ground = r.createMesh(data[1]); m.hasGround = true; }
        m.renderer = &r;
        m.world = &world;
        m.centre = eye;
        m.colliders = world.colliderCount();
        m.age = 0;
    }
    // C1 world debug: into the debug target, never the viewport.
    if (m.hasSolid) DebugTarget::wire(r, m.solid, glm::mat4(1.0f), glm::vec4(1.0f, 0.55f, 0.1f, 0.9f), m.solid);
    if (m.hasGround) DebugTarget::wire(r, m.ground, glm::mat4(1.0f), glm::vec4(0.3f, 0.9f, 0.35f, 0.6f), m.ground);
}

} // namespace

LevelDrawStats drawLevel(Scene& scene, Renderer& r, const Camera& camera, double time, AreaCull& cull, bool editing) {
    DANGINE_ZONE("draw level");
    runDayNight(scene, time); // the day/night cycle's hour, shown (environment.h)
    if (editing) drawLightMarks(scene); // where the lights stand, their reach and aim (light_prefabs.h)
    const LevelView& view = scene.world.view;
    const auto on = [](const char* name) { const CVar* v = cvars().find(name); return !v || v->asBool(); };
    const bool haze = on("r_haze");        // off: distance fog only
    const bool frustumCull = on("r_cull"); // off: every level mesh is drawn
    r.setCamera(camera);
    if (view.sky) {
        SkySettings sky = *view.sky;
        sky.time = static_cast<float>(time);
        r.sky().draw(sky);
    }
    FogSettings fog = view.fog;
    if (!haze) fog.density = fog.scatter = 0.0f;
    r.setFog(fog);
    r.setWorldLight(view.light);
    { // The point and spot lights on lit meshes: the nearest to where the camera looks.
        const glm::vec3 fwd = camera.forward();
        const glm::vec3 focus = fwd.y < -0.05f ? camera.position + fwd * (camera.position.y / -fwd.y) : camera.position;
        std::vector<std::pair<float, SceneLight>> near;
        scene.registry.each<LightSource, Transform>([&](EntityId e, LightSource& l, Transform& t) {
            const float on = l.nightOnly ? 1.0f - scene.world.daylight : 1.0f;
            if (on <= 0.01f || l.intensity <= 0.0f) return;
            SceneLight s;
            s.position = worldPosition(scene, e) + glm::vec3(0.0f, l.height, 0.0f);
            s.radius = l.radius;
            s.color = l.color * l.intensity * on;
            if (l.kind == LightKind::Spot) {
                const glm::vec2 h = math::headingDir(t.yawDeg);
                const float p = glm::radians(l.pitchDeg);
                s.spot = true;
                s.direction = glm::normalize(glm::vec3(h.x * std::cos(p), -std::sin(p), h.y * std::cos(p)));
                s.cosOuter = std::cos(glm::radians(l.coneDeg));
                s.cosInner = std::cos(glm::radians(l.coneDeg * (1.0f - std::clamp(l.softness, 0.0f, 1.0f))));
            }
            near.push_back({glm::length(s.position - focus) - l.radius, s});
        });
        std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<SceneLight> lights;
        for (const auto& [d, l] : near) {
            if (static_cast<int>(lights.size()) == kMaxSceneLights) break;
            lights.push_back(l);
        }
        r.setSceneLights(lights);
        scene.world.view.shownLights = static_cast<int>(lights.size());
    }
    // Level meshes outside the view are skipped (the renderer draws whatever it is given).
    const float aspect = static_cast<float>(r.targetWidth()) / static_cast<float>(std::max(r.targetHeight(), 1));
    const Frustum frustum = cameraFrustum(camera, aspect);
    LevelDrawStats stats;
    cull = cullForCamera(scene, camera, aspect, !editing); // dungeon areas out of sight (area_cull.h)
    {
        DANGINE_ZONE(render::stage::kWorld); // A2: the level's meshes and the entities' (their sprites are queued, drawn by A3)
        for (const LevelView::Static& s : view.statics) {
            if (!cull.shows(s.area)) {
                ++cull.staticsHidden;
                continue;
            }
            if (frustumCull && s.bounds && !frustum.intersects(*s.bounds)) {
                ++stats.culled;
                continue;
            }
            ++stats.drawn;
            const bool sel = s.blockIndex >= 0 && s.blockIndex == scene.selectedBlock, hov = s.blockIndex >= 0 && s.blockIndex == scene.highlightBlock;
            if (sel || hov) r.world().drawMesh(s.mesh, s.texture, glm::mat4(1.0f), glm::vec4(markTint(glm::vec3(1.0f), sel, hov, time), 1.0f));
            else r.world().drawMesh(s.mesh, s.texture, glm::mat4(1.0f));
        }
        renderSystem(scene, r, time, &cull);
    }
    scene.staticsDrawn = stats.drawn;
    scene.staticsCulled = stats.culled;
    if (on("r_show_collision") && cvars().find("r_show_collision")) drawCollisionView(scene, r, camera);
    return stats;
}

} // namespace dangine
