#include "weapons.h"

#include "game_data.h"
#include "hud.h"
#include "player.h"
#include "prefabs.h"
#include "progression.h"
#include "rigs.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <glm/gtc/matrix_transform.hpp>

#include <numbers>

namespace {

using dangine::Entity;

constexpr float kHurtFlash = 0.25f;
constexpr float kArrowGravity = 9.81f * 0.3f; // arrows arc, but gently
constexpr float kArrowHitRadius = 0.55f;

// Rows of assets/data/weapons.csv; rebuilt when the table changes (hot reload, editor).
const std::vector<WeaponDef>& weaponTable() {
    static std::vector<WeaponDef> defs;
    static std::uint64_t built = ~0ull;
    const dangine::DataTable* t = gameTable("weapons");
    if (built == t->version() && !defs.empty()) return defs;
    built = t->version();
    defs.clear();
    for (int r = 0; r < t->rowCount(); ++r) {
        const WeaponDef d;
        WeaponDef w{.id = t->id(r)};
        if (w.id.empty()) continue;
        w.name = t->getString(r, "name", w.id);
        w.model = t->getString(r, "model");
        w.damage = t->getFloat(r, "damage", d.damage);
        w.reach = t->getFloat(r, "reach", d.reach);
        w.arc = t->getFloat(r, "arc", d.arc);
        w.targets = t->getInt(r, "targets", d.targets);
        w.cooldown = t->getFloat(r, "cooldown", d.cooldown);
        w.knockback = t->getFloat(r, "knockback", d.knockback);
        w.arrowSpeed = t->getFloat(r, "arrow_speed", d.arrowSpeed);
        w.price = t->getInt(r, "price", d.price);
        w.attack = t->getString(r, "attack");
        w.attack2 = t->getString(r, "attack2");
        w.attack2Damage = t->getFloat(r, "attack2_damage", d.attack2Damage);
        w.attack2Cooldown = t->getFloat(r, "attack2_cooldown", d.attack2Cooldown);
        if (w.id == "fists") defs.insert(defs.begin(), std::move(w));
        else defs.push_back(std::move(w));
    }
    if (defs.empty() || defs.front().id != "fists") {
        dangine::log::warn("weapons: no 'fists' row in weapons.csv; using defaults");
        defs.insert(defs.begin(), WeaponDef{.id = "fists", .name = "Fists", .damage = 12.0f, .cooldown = 0.45f});
    }
    return defs;
}

Armory* armoryOf(GameContext& ctx) { return ctx.registry.get<Armory>(ctx.playerEntity); }

glm::vec3 bodyCentre(GameContext& ctx, Entity e) {
    return ctx.registry.get<Transform>(e)->position + glm::vec3(0.0f, 0.35f, 0.0f);
}

void fireArrow(GameContext& ctx, const WeaponDef& w) {
    const dangine::Camera& cam = ctx.player->camera();
    const glm::vec3 start = cam.position + cam.forward() * 0.4f - glm::vec3(0.0f, 0.15f, 0.0f);
    const Entity e = ctx.registry.create();
    ctx.registry.add<Name>(e, {"arrow"});
    ctx.registry.add<Transform>(e, {start, glm::degrees(cam.yaw)}); // the model flies tip first along its -z
    ctx.registry.add<ModelVisual>(e, {ctx.assets.model(*ctx.renderer, blockbenchModelPath("arrow"))});
    ctx.registry.add<Projectile>(e, {.velocity = cam.forward() * w.arrowSpeed, .damage = w.damage * playerDamageScale(ctx),
                                     .knockback = w.knockback, .owner = ctx.playerEntity});
}

} // namespace

std::span<const WeaponDef> weaponDefs() { return weaponTable(); }

const WeaponDef* findWeapon(std::string_view id) {
    for (const WeaponDef& w : weaponTable()) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

const WeaponDef& equippedWeapon(const GameContext& ctx) {
    const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity);
    if (!a || a->owned.empty()) return weaponTable()[0];
    const WeaponDef* w = findWeapon(a->owned[static_cast<std::size_t>(a->equipped) % a->owned.size()]);
    return w ? *w : weaponTable()[0];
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

const dangine::Clip* weaponAttackClip(GameContext& ctx, const WeaponDef& w, int which) {
    const std::string& name = which == 1 && !w.attack2.empty() ? w.attack2 : w.attack;
    if (name.empty()) return nullptr;
    const dangine::ClipLibrary* lib = loadAnimLibrary(ctx, kWeaponAttackLibrary);
    return lib ? lib->find(name) : nullptr;
}

float weaponClipSpeed(const dangine::Clip& clip, float cooldown) {
    return std::max(1.0f, clip.duration / std::max(0.05f, cooldown));
}

bool armoryFull(GameContext& ctx) {
    const Armory* a = armoryOf(ctx);
    return a && static_cast<int>(a->owned.size()) > Armory::kSlots;
}

namespace {

// The blow itself: an arrow, or every damageable thing in the cone.
Entity resolveAttack(GameContext& ctx, const WeaponDef& w, int which) {
    const float damageScale = which == 1 ? w.attack2Damage : 1.0f;
    if (w.arrowSpeed > 0.0f) {
        WeaponDef shot = w;
        shot.damage *= damageScale;
        fireArrow(ctx, shot);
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
    for (const auto& [d, e] : inReach) hurtEntity(ctx, e, w.damage * damageScale * playerDamageScale(ctx), eye, w.knockback);
    return inReach.front().second;
}

} // namespace

Entity playerAttack(GameContext& ctx, int which, bool immediate) {
    Armory* armory = armoryOf(ctx);
    if (armory && (armory->cooldown > 0.0f || armory->hitAt >= 0.0f)) return dangine::kNoEntity;
    const WeaponDef& w = equippedWeapon(ctx);
    if (w.arrowSpeed > 0.0f) { // the shot costs an arrow up front
        Inventory* inv = ctx.registry.get<Inventory>(ctx.playerEntity);
        if (!inv || inv->arrows <= 0) {
            ctx.hud->message("Your quiver is empty.");
            return dangine::kNoEntity;
        }
        if (!ctx.cheats.infiniteAmmo()) --inv->arrows;
    }
    const float cooldown = w.cooldown * (which == 1 ? w.attack2Cooldown : 1.0f);
    float hitAt = -1.0f;
    if (const dangine::Clip* clip = immediate ? nullptr : weaponAttackClip(ctx, w, which)) {
        for (const dangine::ClipEvent& ev : clip->events) {
            if (ev.name == "hit" || ev.name == "release") {
                hitAt = ev.time / weaponClipSpeed(*clip, cooldown);
                break;
            }
        }
    }
    if (armory) {
        armory->cooldown = cooldown;
        armory->swing = 0.0f;
        armory->attack = which;
        armory->hitAt = hitAt;
    }
    return hitAt >= 0.0f ? dangine::kNoEntity : resolveAttack(ctx, w, which);
}

bool selectWeapon(GameContext& ctx, int slot) {
    Armory* a = armoryOf(ctx);
    if (!a || slot < 0 || slot >= static_cast<int>(a->owned.size())) return false;
    if (a->equipped != slot) {
        a->equipped = slot;
        a->swing = 1e9f;
        a->hitAt = -1.0f; // a blow still in the air is lost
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

bool giveWeapon(GameContext& ctx, std::string_view id, bool ignoreSlots) {
    Armory* a = armoryOf(ctx);
    if (!a || !findWeapon(id) || std::find(a->owned.begin(), a->owned.end(), id) != a->owned.end()) return false;
    if (ignoreSlots || static_cast<int>(a->owned.size()) <= Armory::kSlots) {
        a->owned.emplace_back(id);
        selectWeapon(ctx, static_cast<int>(a->owned.size()) - 1);
        return true;
    }
    // Full: swap out the weapon in hand (slot 1 if bare-handed); it drops in front of the player.
    const int slot = a->equipped > 0 ? a->equipped : 1;
    const std::string old = a->owned[static_cast<std::size_t>(slot)];
    a->owned[static_cast<std::size_t>(slot)] = std::string(id);
    const dangine::Camera& cam = ctx.player->camera();
    const glm::vec3 ahead = glm::normalize(glm::vec3(cam.forward().x, 0.0f, cam.forward().z) + glm::vec3(1e-4f));
    spawnPrefab(ctx, old, ctx.player->body().position + ahead * 0.9f);
    a->equipped = -1; // force the "ready" message
    selectWeapon(ctx, slot);
    ctx.hud->message(std::format("You drop the {}.", findWeapon(old) ? findWeapon(old)->name : old));
    return true;
}

void armorySystem(GameContext& ctx, float dt) {
    if (Armory* a = armoryOf(ctx)) {
        a->cooldown = std::max(0.0f, a->cooldown - dt);
        a->swing += dt;
        if (a->hitAt >= 0.0f && a->swing >= a->hitAt) { // the clip's "hit" / "release" moment
            a->hitAt = -1.0f;
            resolveAttack(ctx, equippedWeapon(ctx), a->attack);
        }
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

        // Ray along this step's travel: the tip stops where it meets a wall, a block (a ramp's
        // slope too) or the turf.
        const float len = glm::length(delta);
        dangine::RayHit hit;
        if (len > 0.0f && ctx.collision->raycast(t.position, delta / len, len, hit)) {
            t.position = hit.point - delta / len * 0.02f;
            p.stuck = true; // quivering in a wall or the turf for a while
            p.life = 6.0f;
        } else {
            t.position += delta;
        }
    });
}

void drawViewModel(GameContext& ctx, dangine::Renderer& r, double time) {
    const WeaponDef& w = equippedWeapon(ctx);
    const Armory* a = ctx.registry.get<Armory>(ctx.playerEntity);
    if (w.model.empty() || !a || ctx.player->noclip()) return;
    const ModelAsset* model = ctx.assets.model(r, blockbenchModelPath(w.model));
    if (!model) return;
    const bool bow = w.arrowSpeed > 0.0f;

    // Held in camera space (x right, y up, -z ahead), small and close: the same picture as a
    // full-size weapon at arm's length, but it never pokes through a wall you stand against.
    const float shrink = bow ? 0.2f : 0.28f;
    glm::vec3 grip = bow ? glm::vec3(0.07f, -0.07f, -0.2f) : glm::vec3(0.105f, -0.1f, -0.2f);
    float lean = bow ? -5.0f : -28.0f, tilt = bow ? 18.0f : 18.0f, turn = bow ? -70.0f : -25.0f; // bow: its curve shows

    // Walk bob: a figure-of-eight scaled by ground speed.
    const auto& body = ctx.player->body();
    const float speed = body.onGround ? std::min(1.0f, std::hypot(body.velocity.x, body.velocity.z) / 6.0f) : 0.0f;
    const float phase = static_cast<float>(time) * 9.0f;
    grip.x += std::sin(phase * 0.5f) * 0.006f * speed;
    grip.y -= std::abs(std::cos(phase * 0.5f)) * 0.005f * speed;

    // Attack: melee chops forward and across; the bow kicks back toward the player.
    // An attack clip from the library (weapons.csv "attack"): it moves the bone "grip" in the
    // view-model frame (x right, y up, -z away); played fast enough to end before the next attack.
    glm::mat4 clipPose(1.0f);
    const dangine::Clip* clip = nullptr;
    if (!w.attack.empty()) {
        clip = weaponAttackClip(ctx, w, a->attack);
    }
    if (clip && clip->duration > 0.0f) {
        const float speed = weaponClipSpeed(*clip, w.cooldown * (a->attack == 1 ? w.attack2Cooldown : 1.0f));
        const float t = a->swing * speed;
        if (t < clip->duration) {
            const dangine::BoneTRS trs = clip->sample("grip", t);
            clipPose = glm::translate(glm::mat4(1.0f), trs.position * shrink) * glm::mat4_cast(dangine::eulerRotation(trs.rotation)) *
                       glm::scale(glm::mat4(1.0f), trs.scale);
        }
    }
    const float swingTime = std::min(0.3f, w.cooldown * 0.8f);
    if (!clip && a->swing < swingTime) {
        const float k = std::sin(a->swing / swingTime * std::numbers::pi_v<float>);
        if (bow) {
            grip.z += k * 0.03f;
        } else {
            lean -= k * 75.0f;
            tilt += k * 30.0f;
            grip += glm::vec3(-0.06f, 0.02f, -0.02f) * k;
        }
    }
    const glm::mat4 held = glm::scale(
        glm::rotate(glm::rotate(glm::rotate(glm::translate(glm::mat4(1.0f), grip) * clipPose, glm::radians(tilt), {0, 0, 1}),
                                glm::radians(lean), {1, 0, 0}),
                    glm::radians(turn), {0, 1, 0}),
        glm::vec3(shrink));
    const glm::mat4 world = glm::inverse(ctx.player->camera().view()) * held;
    // Lit like the world where the player stands, never pitch black.
    const glm::vec3 light = glm::clamp(
        dangine::sampleGridLight(*ctx.map, ctx.lighting, ctx.player->camera().position), glm::vec3(0.35f), glm::vec3(1.0f));
    for (std::size_t i = 0; i < model->meshes.size(); ++i) r.drawMesh(model->meshes[i], model->textures[i], world, glm::vec4(light, 1.0f));
}
