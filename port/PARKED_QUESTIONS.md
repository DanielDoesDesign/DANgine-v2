# Parked questions (while the user is away, 2026-12-27)

Things decided provisionally so the work could go on, or waiting on an answer. Each says what was
done and what to confirm.

1. **Mouse side buttons (engine input).** The source binds dodge to mouse X2 and place mode to
   mouse X1. The engine's `Key` has only Mouse 1–3. Add "Mouse 4" / "Mouse 5" to the engine input?
   Until then dodge stays on Space and placement on B.
2. **SelfHit and grenade health went into the engine combat module** (`damage.h` `SelfHit`,
   `ProjectileSpec::health` / `impactDamage`). They mirror the source's agent.gd and grenade.gd,
   and `applyHit` had no hook for the game to veto a self-hit. Confirm the engine side, or move them.
3. **Knockback halved** in projectiles.csv, explosions.csv and guns.csv (source values x 0.5).
   Tune further with `sf_reload_data`.
