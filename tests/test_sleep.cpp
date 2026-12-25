// Sleeping (game/sandbox/src/sleep.h): far sleepers get Asleep and their systems skip them; near
// ones wake; the player and anything fighting it never sleep. No window: the systems run on a bare
// GameContext (no map or collision, which only awake entities would touch).
#include "rigs.h"
#include <dangine/sleep.h>
#include "systems.h"

#include <dangine/core_systems.h>
#include <doctest/doctest.h>

namespace {

struct World {
    GameContext ctx;
    dangine::Entity player, slime;
    World(glm::vec3 slimeAt) {
        player = ctx.scene.registry.create();
        ctx.scene.registry.add<PlayerTag>(player);
        ctx.scene.registry.add<dangine::Transform>(player, {.position = {0.0f, 0.0f, 0.0f}});
        ctx.scene.playerEntity = player;
        slime = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Transform>(slime, {.position = slimeAt});
        Brain brain;
        brain.thinkTimer = 5.0f;
        ctx.scene.registry.add<Brain>(slime, brain);
        dangine::Body body;
        body.controller.position = slimeAt;
        body.input.jump = true;
        body.input.move.y = 1.0f;
        ctx.scene.registry.add<dangine::Body>(slime, body);
        ctx.scene.registry.add<Attacker>(slime, {.timer = 0.5f});
        ctx.scene.registry.add<dangine::Animator>(slime);
    }
    bool asleep() const { return ctx.scene.registry.has<dangine::Asleep>(slime); }
};

} // namespace

TEST_CASE("sleep: a far slime sleeps, holds still and stops thinking; it wakes when the player comes near") {
    World w({100.0f, 0.0f, 0.0f});
    dangine::sleepSystem(w.ctx.scene, 40.0f, 8.0f);
    REQUIRE(w.asleep());
    CHECK(dangine::sleepCounts(w.ctx.scene).asleep == 1);
    CHECK(dangine::sleepCounts(w.ctx.scene).awake == 0);

    for (int i = 0; i < 10; ++i) {
        brainSystem(w.ctx, 0.1f);
        dangine::bodySystem(w.ctx.scene, 0.1f);
        combatSystem(w.ctx, 0.1f);
        dangine::animatorSystem(w.ctx.scene, 0.1f);
    }
    const Brain& brain = *w.ctx.scene.registry.get<Brain>(w.slime);
    const dangine::Body& body = *w.ctx.scene.registry.get<dangine::Body>(w.slime);
    CHECK(brain.thinkTimer == doctest::Approx(5.0f)); // did not think
    CHECK(body.input.jump);                          // its input was not touched either
    CHECK(body.controller.position.x == doctest::Approx(100.0f));
    CHECK(body.controller.velocity.y == doctest::Approx(0.0f)); // no gravity, no hop
    CHECK(w.ctx.scene.registry.get<dangine::Transform>(w.slime)->position.x == doctest::Approx(100.0f));
    CHECK(w.ctx.scene.registry.get<Attacker>(w.slime)->timer == doctest::Approx(0.5f));

    // Hysteresis: between the wake radius and wake + margin it stays asleep.
    w.ctx.scene.registry.get<dangine::Transform>(w.player)->position = {56.0f, 0.0f, 0.0f}; // 44 m away
    dangine::sleepSystem(w.ctx.scene, 40.0f, 8.0f);
    CHECK(w.asleep());

    // Inside the wake radius: awake.
    w.ctx.scene.registry.get<dangine::Transform>(w.player)->position = {70.0f, 0.0f, 0.0f}; // 30 m away
    dangine::sleepSystem(w.ctx.scene, 40.0f, 8.0f);
    CHECK_FALSE(w.asleep());
    CHECK(dangine::sleepCounts(w.ctx.scene).awake == 1);

    // And an awake one stays awake until it passes wake + margin.
    w.ctx.scene.registry.get<dangine::Transform>(w.player)->position = {56.0f, 0.0f, 0.0f};
    dangine::sleepSystem(w.ctx.scene, 40.0f, 8.0f);
    CHECK_FALSE(w.asleep());
    w.ctx.scene.registry.get<dangine::Transform>(w.player)->position = {40.0f, 0.0f, 0.0f}; // 60 m away
    dangine::sleepSystem(w.ctx.scene, 40.0f, 8.0f);
    CHECK(w.asleep());
}

TEST_CASE("sleep: the player and anything fighting it never sleep") {
    World w({100.0f, 0.0f, 0.0f});
    w.ctx.scene.registry.add<dangine::Animator>(w.player); // the player is a sleeper by components, but never sleeps
    w.ctx.scene.registry.get<Brain>(w.slime)->state = Brain::State::Chase;
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    CHECK_FALSE(w.ctx.scene.registry.has<dangine::Asleep>(w.player));
    CHECK_FALSE(w.asleep());

    // Calmed down: it sleeps; hurt: it wakes at once, wherever it is.
    w.ctx.scene.registry.get<Brain>(w.slime)->state = Brain::State::Wander;
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    CHECK(w.asleep());
    w.ctx.scene.registry.add<Health>(w.slime, {.hurtFlash = 0.2f});
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    CHECK_FALSE(w.asleep());

    // No player at all: nothing sleeps.
    w.ctx.scene.registry.get<Health>(w.slime)->hurtFlash = 0.0f;
    w.ctx.scene.playerEntity = dangine::kNoEntity;
    dangine::sleepSystem(w.ctx.scene, 40.0f);
    CHECK_FALSE(w.asleep());
}
