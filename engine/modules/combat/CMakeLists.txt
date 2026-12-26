# dangine_combat: health, teams and friendly fire, damage events, projectiles, hitscan and radial
# explosions (docs/engine/combat.md). The mechanism only: a game defines its weapons as data and
# subscribes to the events (hit, death, explosion, impact) to give them meaning.
dangine_module(combat
    src/team.cpp
    src/damage.cpp
    src/explosion.cpp
    src/projectile.cpp
    src/combat.cpp
)
