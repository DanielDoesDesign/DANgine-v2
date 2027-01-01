# The Weapons tab

The studio's **Weapons** tab edits one gun at a time: what it looks like, where it is held, where its
shots leave, and what it links to (`docs/design/WEAPONS.md`). The engine gives the tab and its bench
(`docs/editor/bench.md`); the game fills it through `setStudioWorkspace("Weapons", ...)`
(`studio_workspace.h`). Squadfare's panels are `game/squadfare/src/editor/weapons_tab.cpp`, shown in
the game's colour. Studio-only.

## Panels

- **Guns** (left): every gun in `guns.csv`, by slot. A click opens one.
- **View** (middle): the bench. The gun's model stands at the origin at its scale, on a grid of 10 cm
  cells. Its **points** are arrows: forward (+z) orange, up (+y) green. A click near one picks it, and a
  drag moves it over the plane at its height. The bench here is about the model, so it has no Game
  pixels. A point inside the model is hidden by it: pick it in the Gun panel's list instead.
- **Gun** (right): Save and Revert, then:
  - **Model**: its file (File... picks from `assets/models`), and its **scale** (one number).
  - **Links**: the **projectile** it launches (a `projectiles.csv` id; the projectile's look stays in
    the projectile's file (`projectile_visuals` table)) and the **muzzle effect** (a particle effect from `assets/effects`).
  - **Points**: the **grip** (where the hand holds it) and the **muzzle** (where shots leave, along its
    forward; a projectile's up is its up). The picked one shows its position and pitch / yaw / roll, in
    the model's space before its scale.

**Save** writes the gun's file, `assets/guns/<id>.json` (`guns/gun_file.h`), in both copies, and the
game's guns take it at once (`reloadGunFiles`): the next shot leaves from the new muzzle.

## Console

`ed_tab weapons` opens the tab. `ed_weapons` describes it: the gun open, its model, scale and links, a
line per point, the bench's size and renders.
