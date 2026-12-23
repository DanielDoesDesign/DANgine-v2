#include "systems.h"

#include "hud.h"
#include "player.h"
#include "prefabs.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <format>

using dangine::Entity;

namespace {
constexpr float kPlayerReach = 1.8f;
constexpr float kPlayerDamage = 12.0f;
constexpr float kHurtFlash = 0.25f;

float wrapRad(float a) {
    while (a > glm::pi<float>()) a -= glm::two_pi<float>();
    while (a < -glm::pi<float>()) a += glm::two_pi<float>();
    return a;
}

std::uint32_t nextRandom(std::uint32_t& s) { // xorshift32: deterministic per entity
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
}

glm::mat4 modelMatrix(const Transform& t) {
    return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), t.position), glm::radians(t.yawDeg), {0, 1, 0}),
                      t.scale);
}

float horizontal(const glm::vec3& a, const glm::vec3& b) { return std::hypot(a.x - b.x, a.z - b.z); }
} // namespace

const char* brainStateName(Brain::State s) {
    switch (s) {
    case Brain::State::Wander: return "wander";
    case Brain::State::Chase: return "chase";
    case Brain::State::Attack: return "attack";
    }
    return "?";
}

void lightingSystem(GameContext& ctx) {
    auto& reg = ctx.registry;
    const glm::vec3 sunDirection = ctx.lighting.sunDirection, sunColor = ctx.lighting.sunColor; // set by the level
    ctx.lighting = {};
    ctx.lighting.ambient = ctx.map->ambient;
    ctx.lighting.sunDirection = sunDirection;
    ctx.lighting.sunColor = sunColor;
    reg.each<LightSource, Transform>([&](Entity, LightSource& l, Transform& t) {
        ctx.lighting.lights.push_back({t.position + glm::vec3(0.0f, l.height, 0.0f), l.color, l.radius});
    });
    // Static sprites: one light sample each.
    reg.each<SpriteVisual, Transform>([&](Entity e, SpriteVisual& s, Transform& t) {
        if (reg.has<Body>(e)) return;
        const glm::vec3 light = s.fullbright ? glm::vec3(1.0f)
                                             : dangine::sampleGridLight(*ctx.map, ctx.lighting,
                                                                        t.position + glm::vec3(0, 0.5f, 0));
        reg.add<LitTint>(e, {light});
    });
    // Static models: bake a lit copy per instance.
    reg.each<ModelVisual, Transform>([&](Entity e, ModelVisual& m, Transform& t) {
        if (reg.has<Body>(e) || !m.model) return;
        for (dangine::MeshHandle h : m.baked) ctx.renderer->destroyMesh(h);
        m.baked.clear();
        for (const dangine::ModelPart& part : m.model->obj.parts) {
            dangine::MeshData mesh = part.mesh;
            dangine::bakeGridLighting(mesh, *ctx.map, ctx.lighting, modelMatrix(t));
            m.baked.push_back(ctx.renderer->createMesh(mesh));
        }
    });
}

void playerSyncSystem(GameContext& ctx) {
    if (Transform* t = ctx.registry.get<Transform>(ctx.playerEntity)) {
        t->position = ctx.player->body().position;
        t->yawDeg = glm::degrees(ctx.player->camera().yaw);
    }
}

void pickupSystem(GameContext& ctx) {
    auto& reg = ctx.registry;
    Inventory* inv = reg.get<Inventory>(ctx.playerEntity);
    const Transform* pt = reg.get<Transform>(ctx.playerEntity);
    if (!inv || !pt || pt->position.y > 1.0f) return;
    const int total = inv->gems + static_cast<int>(reg.count<Pickup>());
    reg.each<Pickup, Transform>([&](Entity e, Pickup& p, Transform& t) {
        if (horizontal(pt->position, t.position) >= p.radius) return;
        if (p.item == "gem") {
            ++inv->gems;
            ctx.hud->message(inv->gems == total ? std::format("You take the last gem! ({0}/{0})", total)
                                                : std::format("You pick up a gem. ({}/{})", inv->gems, total));
        }
        reg.destroy(e);
    });
}

void brainSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.registry;
    const Transform* target = reg.get<Transform>(ctx.playerEntity);
    reg.each<Brain, Body, Transform>([&](Entity e, Brain& brain, Body& body, Transform& t) {
        const glm::vec3 pos = body.controller.position;
        body.input = {};
        glm::vec3 goal = pos;
        bool moving = false;

        // Senses: can it see the player?
        const float dist = target ? horizontal(pos, target->position) : 1e9f;
        const bool sees = target && !ctx.player->noclip() && dist < brain.sightRange &&
                          dangine::gridLineOfSight(*ctx.map, pos + glm::vec3(0, 0.4f, 0),
                                                   target->position + glm::vec3(0, 1.0f, 0));
        const Attacker* attacker = reg.get<Attacker>(e);
        const float reach = attacker ? attacker->range * 0.85f : brain.attackRange;

        if (sees && dist <= reach) {
            brain.state = Brain::State::Attack;
            goal = target->position;
        } else if (sees) {
            brain.state = Brain::State::Chase;
            goal = target->position;
            moving = true;
            brain.path.clear();
        } else {
            if (brain.state != Brain::State::Wander) brain.path.clear();
            brain.state = Brain::State::Wander;
            brain.thinkTimer -= dt;
            if (brain.path.empty() && brain.thinkTimer <= 0.0f) {
                // Pick a random open tile within 3 tiles and walk there.
                const glm::ivec2 from = dangine::gridTileAt(*ctx.map, pos);
                const glm::ivec2 to = from + glm::ivec2(static_cast<int>(nextRandom(brain.rng) % 7) - 3,
                                                        static_cast<int>(nextRandom(brain.rng) % 7) - 3);
                for (glm::ivec2 tile : dangine::findGridPath(*ctx.map, from, to)) {
                    brain.path.push_back(dangine::gridTileCenter(*ctx.map, tile));
                }
                brain.waypoint = brain.path.size() > 1 ? 1 : 0;
                brain.thinkTimer = 1.5f + static_cast<float>(nextRandom(brain.rng) % 100) / 40.0f;
            }
            if (brain.waypoint < brain.path.size()) {
                goal = brain.path[brain.waypoint];
                moving = true;
                if (horizontal(pos, goal) < 0.4f && ++brain.waypoint >= brain.path.size()) {
                    brain.path.clear();
                    moving = false;
                }
            }
        }

        // Face the goal (smoothly) and hop toward it.
        const glm::vec3 d = goal - pos;
        if (glm::length(glm::vec2(d.x, d.z)) > 0.05f) {
            const float desired = std::atan2(-d.x, -d.z);
            const float current = glm::radians(t.yawDeg) - glm::pi<float>(); // model faces +Z: yaw 0 = camera -Z
            const float turned = current + std::clamp(wrapRad(desired - current), -6.0f * dt, 6.0f * dt);
            t.yawDeg = glm::degrees(turned + glm::pi<float>());
            if (moving) {
                body.input.yaw = desired;
                body.input.move.y = 1.0f;
                body.input.jump = true; // slimes travel by hopping
            }
        }
    });
}

void bodySystem(GameContext& ctx, float dt) {
    const Transform* player = ctx.registry.get<Transform>(ctx.playerEntity);
    ctx.registry.each<Body, Transform>([&](Entity e, Body& body, Transform& t) {
        body.controller.update(*ctx.collision, body.input, dt, body.settings);
        // Bodies are not in the static world, so keep them out of the player's space by hand.
        if (player && !ctx.player->noclip()) {
            const glm::vec3 d = body.controller.position - player->position;
            const float dist = glm::length(glm::vec2(d.x, d.z));
            const float minDist = body.settings.halfWidth + ctx.player->settings().halfWidth + 0.15f;
            if (dist < minDist && std::abs(d.y) < 1.5f) {
                const glm::vec2 dir = dist > 1e-4f ? glm::vec2(d.x, d.z) / dist : glm::vec2(1.0f, 0.0f);
                const glm::vec3 push(dir.x * (minDist - dist), 0.0f, dir.y * (minDist - dist));
                body.controller.position += ctx.collision->move(body.controller.bounds(body.settings), push).moved;
            }
        }
        t.position = body.controller.position;
        if (const Squash* sq = ctx.registry.get<Squash>(e)) {
            const float stretch = std::clamp(1.0f + body.controller.velocity.y * sq->amount, 0.75f, 1.3f);
            t.scale = {1.0f / std::sqrt(stretch), stretch, 1.0f / std::sqrt(stretch)};
        }
    });
}

void combatSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.registry;
    Health* playerHp = reg.get<Health>(ctx.playerEntity);
    const Transform* pt = reg.get<Transform>(ctx.playerEntity);
    reg.each<Health>([&](Entity, Health& h) { h.hurtFlash = std::max(0.0f, h.hurtFlash - dt); });

    reg.each<Attacker, Transform>([&](Entity e, Attacker& a, Transform& t) {
        a.timer = std::max(0.0f, a.timer - dt);
        const Brain* brain = reg.get<Brain>(e);
        if (!playerHp || !pt || a.timer > 0.0f || (brain && brain->state != Brain::State::Attack)) return;
        if (horizontal(t.position, pt->position) > a.range) return;
        a.timer = a.cooldown;
        playerHp->hp = std::max(0.0f, playerHp->hp - a.damage);
        playerHp->hurtFlash = kHurtFlash;
        const std::string& kind = reg.get<Name>(e)->kind;
        ctx.hud->message(std::format("The {} hits you! (HP {:.0f})", kind, playerHp->hp));
    });

    // Deaths: monsters drop loot and vanish; the player wakes at the entrance.
    reg.each<Health, Transform>([&](Entity e, Health& h, Transform& t) {
        if (h.hp > 0.0f) return;
        if (e == ctx.playerEntity) {
            ctx.hud->message("You collapse... and wake at the entrance.");
            ctx.player->spawn(*ctx.map, *ctx.collision);
            h.hp = h.max;
            return;
        }
        ctx.hud->message(std::format("The {} bursts!", reg.get<Name>(e)->kind));
        if (const Loot* loot = reg.get<Loot>(e)) {
            const std::string prefab = loot->prefab;
            const glm::vec3 at = t.position;
            reg.destroy(e);
            const Entity drop = spawnPrefab(ctx, prefab, at);
            if (drop != dangine::kNoEntity) {
                reg.add<LitTint>(drop, {dangine::sampleGridLight(*ctx.map, ctx.lighting, at + glm::vec3(0, 0.5f, 0))});
            }
            return;
        }
        reg.destroy(e);
    });
}

void portalSystem(GameContext& ctx) {
    const Transform* pt = ctx.registry.get<Transform>(ctx.playerEntity);
    if (!pt || ctx.travel || ctx.player->noclip()) return;
    const glm::vec3 feet = pt->position + glm::vec3(0.0f, 0.1f, 0.0f);
    ctx.registry.each<Portal>([&](Entity, Portal& p) {
        if (ctx.travel) return;
        const auto& b = p.trigger;
        if (feet.x > b.min.x && feet.x < b.max.x && feet.y > b.min.y && feet.y < b.max.y && feet.z > b.min.z &&
            feet.z < b.max.z) {
            ctx.travel = Travel{p.level, p.spawn, p.message};
        }
    });
}

Entity playerAttack(GameContext& ctx) {
    auto& reg = ctx.registry;
    const glm::vec3 eye = ctx.player->camera().position;
    const glm::vec3 fwd = ctx.player->camera().forward();
    Entity best = dangine::kNoEntity;
    float bestDist = kPlayerReach;
    reg.each<Health, Transform>([&](Entity e, Health&, Transform& t) {
        if (e == ctx.playerEntity) return;
        const glm::vec3 to = t.position + glm::vec3(0, 0.3f, 0) - eye;
        const float d = glm::length(glm::vec2(to.x, to.z));
        const float facing = glm::dot(glm::normalize(glm::vec2(to.x, to.z)), glm::normalize(glm::vec2(fwd.x, fwd.z)));
        if (d < bestDist && facing > 0.7f) { // within reach and roughly in front (~45 degrees)
            best = e;
            bestDist = d;
        }
    });
    if (best == dangine::kNoEntity) {
        ctx.hud->message("You swing at the air.");
        return best;
    }
    Health* h = reg.get<Health>(best);
    h->hp -= kPlayerDamage;
    h->hurtFlash = kHurtFlash;
    if (Body* body = reg.get<Body>(best)) { // knock back
        const glm::vec3 away = glm::normalize(glm::vec3(body->controller.position.x - eye.x, 0.0f,
                                                        body->controller.position.z - eye.z));
        body->controller.velocity += away * 4.0f + glm::vec3(0, 2.5f, 0);
        body->controller.onGround = false;
    }
    if (h->hp > 0.0f) ctx.hud->message(std::format("You hit the {}.", reg.get<Name>(best)->kind));
    return best;
}

void renderSystem(GameContext& ctx, dangine::Renderer& r, double time) {
    auto& reg = ctx.registry;
    const auto hurt = [&](Entity e, glm::vec3 c) {
        const Health* h = reg.get<Health>(e);
        return (h && h->hurtFlash > 0.0f) ? glm::vec3(1.6f, 0.4f, 0.4f) : c;
    };
    reg.each<SpriteVisual, Transform>([&](Entity e, SpriteVisual& s, Transform& t) {
        const LitTint* lit = reg.get<LitTint>(e);
        glm::vec3 light = lit ? lit->light : glm::vec3(1.0f);
        light = glm::max(light, glm::vec3(s.minLight));
        const double at = time + s.phase + static_cast<double>(e) * 0.37;
        const int frame = s.frames > 1 ? static_cast<int>(at * s.fps) % s.frames : 0;
        const float lift = s.lift + s.bob * static_cast<float>(std::sin(at * 3.0));
        r.drawSprite(s.texture, t.position + glm::vec3(0, lift, 0), s.size, dangine::spriteFrame(frame, s.frames),
                     glm::vec4(hurt(e, light), 1.0f));
    });
    reg.each<ModelVisual, Transform>([&](Entity e, ModelVisual& m, Transform& t) {
        if (!m.model) return;
        const glm::mat4 mm = modelMatrix(t);
        if (!m.baked.empty()) {
            for (std::size_t i = 0; i < m.baked.size(); ++i) r.drawMesh(m.baked[i], m.model->textures[i], mm);
            return;
        }
        // Moving model: light sampled where it stands now.
        const glm::vec3 light =
            dangine::sampleGridLight(*ctx.map, ctx.lighting, t.position + glm::vec3(0, 0.5f, 0));
        const glm::vec4 tint(hurt(e, light), 1.0f);
        for (std::size_t i = 0; i < m.model->meshes.size(); ++i) {
            r.drawMesh(m.model->meshes[i], m.model->textures[i], mm, tint);
        }
    });
}
