#include "weapons.h"

#include "hud.h"
#include "player.h"
#include "progression.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <numbers>

namespace {

using dangine::Entity;

constexpr float kHurtFlash = 0.25f;
constexpr float kArrowGravity = 9.81f * 0.3f; // arrows arc, but gently
constexpr float kArrowHitRadius = 0.55f;

// id, name, sprite, damage, reach, arc, targets, cooldown, knockback, arrowSpeed, price
constexpr std::array kWeapons{
    WeaponDef{"fists", "Fists", "", 12.0f, 1.8f, 0.70f, 1, 0.45f, 4.0f, 0.0f, 0},
    WeaponDef{"dagger", "Dagger", "assets/textures/dagger.png", 14.0f, 1.7f, 0.75f, 1, 0.25f, 2.0f, 0.0f, 2},
    WeaponDef{"sword", "Sword", "assets/textures/sword.png", 18.0f, 2.1f, 0.55f, 2, 0.50f, 4.0f, 0.0f, 4},
    WeaponDef{"axe", "Axe", "assets/textures/axe.png", 26.0f, 2.0f, 0.60f, 3, 0.80f, 5.0f, 0.0f, 5},
    WeaponDef{"hammer", "Hammer", "assets/textures/hammer.png", 38.0f, 1.9f, 0.70f, 1, 1.15f, 9.0f, 0.0f, 7},
    WeaponDef{"bow", "Bow", "assets/textures/bow.png", 22.0f, 0.0f, 1.00f, 1, 0.65f, 3.0f, 30.0f, 4},
};

Armory* armoryOf(GameContext& ctx) { return ctx.registry.get<Armory>(ctx.playerEntity); }

glm::vec3 bodyCentre(GameContext& ctx, Entity e) {
    return ctx.registry.get<Transform>(e)->position + glm::vec3(0.0f, 0.35f, 0.0f);
}

void fireArrow(GameContext& ctx, const WeaponDef& w) {
    const dangine::Camera& cam = ctx.player->camera();
    const glm::vec3 start = cam.position + cam.forward() * 0.4f - glm::vec3(0.0f, 0.15f, 0.0f);
    const Entity e = ctx.registry.create();
    ctx.registry.add<Name>(e, {"arrow"});
    ctx.registry.add<Transform>(e, {start});
    ctx.registry.add<SpriteVisual>(e, {.texture = ctx.assets.texture(*ctx.renderer, "assets/textures/arrow.png"),
                                       .size = {0.45f, 0.45f}, .lift = -0.22f});
    ctx.registry.add<LitTint>(e, {dangine::sampleGridLight(*ctx.map, ctx.lighting, start)});
    ctx.registry.add<Projectile>(e, {.velocity = cam.forward() * w.arrowSpeed, .damage = w.damage * playerDamageScale(ctx),
                                     .knockback = w.knockback, .owner = ctx.playerEntity});
}

} // namespace

std::span<const WeaponDef> weaponDefs() { return kWeapons; }

const WeaponDef* findWeapon(std::string_view id) {
    for (const WeaponDef& w : kWeapons) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

const WeaponDef& equippedWeapon(const GameContext& ctx) {
    const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity);
    if (!a || a->owned.empty()) return kWeapons[0];
    const WeaponDef* w = findWeapon(a->owned[static_cast<std::size_t>(a->equipped) % a->owned.size()]);
    return w ? *w : kWeapons[0];
}

void hurtEntity(GameContext& ctx, Entity target, float damage, const glm::vec3& from, float knockback) {
    Health* h = ctx.registry.get<Health>(target);
    if (!h) return;
    h->hp -= damage;
    h->hurtFlash = kHurtFlash;
    if (Body* body = ctx.registry.get<Body>(target)) {
        glm::vec3 away(body->controller.position.x - from.x, 0.0f, body->controller.position.z - from.z);
        away = glm::length(away) > 1e-4f ? glm::normalize(away) : glm::vec3(0.0f);
        body->controller.velocity += away * knockback + glm::vec3(0.0f, 1.5f + knockback * 0.2f, 0.0f);
        body->controller.onGround = false;
    }
    if (h->hp > 0.0f) ctx.hud->message(std::format("You hit the {}.", ctx.registry.get<Name>(target)->kind));
}

Entity playerAttack(GameContext& ctx) {
    Armory* armory = armoryOf(ctx);
    if (armory && armory->cooldown > 0.0f) return dangine::kNoEntity;
    const WeaponDef& w = equippedWeapon(ctx);
    if (armory) {
        armory->cooldown = w.cooldown;
        armory->swing = 0.0f;
    }
    if (w.arrowSpeed > 0.0f) {
        Inventory* inv = ctx.registry.get<Inventory>(ctx.playerEntity);
        if (!inv || inv->arrows <= 0) {
            ctx.hud->message("Your quiver is empty.");
            return dangine::kNoEntity;
        }
        if (!ctx.cheats.infiniteAmmo()) --inv->arrows;
        fireArrow(ctx, w);
        return dangine::kNoEntity; // the arrow hits (or not) later
    }

    // Melee: everything damageable inside the cone, nearest first, up to the weapon's cleave.
    const glm::vec3 eye = ctx.player->camera().position;
    const glm::vec3 fwd = ctx.player->camera().forward();
    const glm::vec2 fwd2 = glm::normalize(glm::vec2(fwd.x, fwd.z));
    std::vector<std::pair<float, Entity>> inReach;
    ctx.registry.each<Health, Transform>([&](Entity e, Health&, Transform& t) {
        if (e == ctx.playerEntity) return;
        const glm::vec3 to = t.position + glm::vec3(0, 0.3f, 0) - eye;
        const float d = glm::length(glm::vec2(to.x, to.z));
        if (d >= w.reach || std::abs(to.y) > 2.0f) return;
        if (d > 0.3f && glm::dot(glm::vec2(to.x, to.z) / d, fwd2) < w.arc) return;
        inReach.emplace_back(d, e);
    });
    if (inReach.empty()) {
        ctx.hud->message(w.id == "fists" ? "You swing at the air." : std::format("Your {} cuts the air.", w.name));
        return dangine::kNoEntity;
    }
    std::sort(inReach.begin(), inReach.end());
    if (inReach.size() > static_cast<std::size_t>(w.targets)) inReach.resize(static_cast<std::size_t>(w.targets));
    for (const auto& [d, e] : inReach) hurtEntity(ctx, e, w.damage * playerDamageScale(ctx), eye, w.knockback);
    return inReach.front().second;
}

bool selectWeapon(GameContext& ctx, int slot) {
    Armory* a = armoryOf(ctx);
    if (!a || slot < 0 || slot >= static_cast<int>(a->owned.size())) return false;
    if (a->equipped != slot) {
        a->equipped = slot;
        a->swing = 1e9f;
        ctx.hud->message(std::format("You ready the {}.", equippedWeapon(ctx).name));
    }
    return true;
}

void cycleWeapon(GameContext& ctx, int step) {
    const Armory* a = armoryOf(ctx);
    if (!a || a->owned.size() < 2) return;
    const int n = static_cast<int>(a->owned.size());
    selectWeapon(ctx, ((a->equipped + step) % n + n) % n);
}

bool giveWeapon(GameContext& ctx, std::string_view id) {
    Armory* a = armoryOf(ctx);
    if (!a || !findWeapon(id) || std::find(a->owned.begin(), a->owned.end(), id) != a->owned.end()) return false;
    a->owned.emplace_back(id);
    selectWeapon(ctx, static_cast<int>(a->owned.size()) - 1);
    return true;
}

void armorySystem(GameContext& ctx, float dt) {
    if (Armory* a = armoryOf(ctx)) {
        a->cooldown = std::max(0.0f, a->cooldown - dt);
        a->swing += dt;
    }
}

void projectileSystem(GameContext& ctx, float dt) {
    auto& reg = ctx.registry;
    reg.each<Projectile, Transform>([&](Entity e, Projectile& p, Transform& t) {
        p.life -= dt;
        if (p.life <= 0.0f) {
            reg.destroy(e);
            return;
        }
        if (p.stuck) return;
        p.velocity.y -= kArrowGravity * dt;
        const glm::vec3 delta = p.velocity * dt;

        // Anything damageable near the segment travelled this step? (closest point on segment)
        Entity victim = dangine::kNoEntity;
        float best = kArrowHitRadius;
        reg.each<Health, Transform>([&](Entity other, Health&, Transform&) {
            if (other == p.owner) return;
            const glm::vec3 c = bodyCentre(ctx, other);
            const float len2 = glm::dot(delta, delta);
            const float s = len2 > 0.0f ? std::clamp(glm::dot(c - t.position, delta) / len2, 0.0f, 1.0f) : 0.0f;
            const float d = glm::length(t.position + delta * s - c);
            if (d < best) {
                best = d;
                victim = other;
            }
        });
        if (victim != dangine::kNoEntity) {
            hurtEntity(ctx, victim, p.damage, t.position, p.knockback);
            reg.destroy(e);
            return;
        }

        const dangine::AABB box{t.position - glm::vec3(0.05f), t.position + glm::vec3(0.05f)};
        const dangine::MoveResult moved = ctx.collision->move(box, delta);
        t.position += moved.moved;
        if (moved.blocked[0] || moved.blocked[1] || moved.blocked[2]) {
            p.stuck = true; // quivering in a wall or the turf for a while
            p.life = 6.0f;
        }
    });
}

void drawViewModel(GameContext& ctx, dangine::Renderer& r, double time) {
    const WeaponDef& w = equippedWeapon(ctx);
    const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity);
    if (w.sprite.empty() || !a || ctx.player->noclip()) return;
    const dangine::TextureHandle tex = ctx.assets.texture(r, std::string(w.sprite));
    const glm::vec2 ui = r.uiSize();
    const float size = std::floor(ui.y * 0.46f); // a 32 px sprite at a whole-ish multiple

    // Walk bob: a figure-of-eight scaled by ground speed.
    const auto& body = ctx.player->body();
    const float speed = body.onGround ? std::min(1.0f, std::hypot(body.velocity.x, body.velocity.z) / 6.0f) : 0.0f;
    const float phase = static_cast<float>(time) * 9.0f;
    const float bob = ui.y / 200.0f; // sway in screen terms, whatever the UI scale
    float x = ui.x * 0.60f + std::sin(phase * 0.5f) * 5.0f * bob * speed;
    float y = ui.y - size * 0.80f + std::abs(std::cos(phase * 0.5f)) * 4.0f * bob * speed;

    // Attack: melee chops up-left and back; the bow kicks back toward the player.
    const float swingTime = std::min(0.3f, w.cooldown * 0.8f);
    if (a->swing < swingTime) {
        const float k = std::sin(a->swing / swingTime * std::numbers::pi_v<float>);
        if (w.arrowSpeed > 0.0f) {
            y += k * size * 0.12f;
            x += k * size * 0.05f;
        } else {
            x -= k * size * 0.45f;
            y -= k * size * 0.25f;
        }
    }
    // Lit like the world where the player stands, never pitch black.
    const glm::vec3 light = glm::max(
        dangine::sampleGridLight(*ctx.map, ctx.lighting, ctx.player->camera().position), glm::vec3(0.35f));
    r.drawImage(tex, std::floor(x), std::floor(y), size, size, {0.0f, 0.0f, 1.0f, 1.0f}, glm::vec4(glm::min(light, glm::vec3(1.0f)), 1.0f));
}
