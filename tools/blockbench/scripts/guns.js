// Guns and launchers, their projectiles and their ammo boxes, in the prop set's style (see assets.js:
// cubes only, whole-unit sizes, 1 texel per unit, one palette). Guns are rigged like the other weapons
// (every cube in one bone `grip` at the origin: the hand on the grip) and point forward along -z,
// as the crossbow does; the game holds them low and to the right (weapons.cpp, WeaponDef::gun()).
// Projectiles fly tip first along -z. Ammo boxes stand on the ground.
// Run (hidden Blockbench): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/guns.js
// Only some: node tools/blockbench/bb.mjs "globalThis.BB_ONLY=['shotgun']" first (null again after).
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png (+ .bbmodel for the guns) and tools/blockbench/models/<name>.bbmodel.
// @include lib.js

const gun = (name, parts) => ({ name, parts, bones: [{ name: 'grip', origin: [0, 0, 0] }], save: [`${OUT}/${name}.bbmodel`] });
const handle = () => b('darkplanks', [-1, -5, 0], [1, 0, 2], { grain: 'v' });

const GUNS = [
    // Shotgun: one barrel over a wooden pump, a straight stock.
    gun('shotgun', [
        handle(),
        b('planks', [-1, -2, 2], [1, 1, 10], { grain: 'h' }),
        b('iron', [-1, 0, -4], [1, 2, 2]),
        b('iron', [-1, 1, -18], [1, 2, -4]),
        b('darkplanks', [-1, -1, -13], [1, 1, -6], { grain: 'h' }),
        b('brass', [-1, 2, -17], [1, 3, -16]),
    ]),
    // Double shotgun: two barrels side by side, short and wide, a heavy stock.
    gun('double_shotgun', [
        handle(),
        b('darkplanks', [-2, -3, 1], [2, 1, 10], { grain: 'h' }),
        b('iron', [-2, -1, -3], [2, 2, 1]),
        b('iron', [-2, 0, -15], [0, 2, -3]), b('iron', [0, 0, -15], [2, 2, -3]),
        b('brass', [-2, -1, -9], [2, 0, -5]),
    ]),
    // Spike gun: a boxy body, two short barrels, a brass feed drum on top.
    gun('spike_gun', [
        handle(),
        b('iron', [-2, -1, -8], [2, 3, 4]),
        b('iron', [-2, 0, -14], [0, 2, -8]), b('iron', [0, 0, -14], [2, 2, -8]),
        b('brass', [-2, -1, -9], [2, 3, -8]),
        b('brass', [-1, 3, -5], [1, 5, 1]),
        b('darkplanks', [-1, -1, 4], [1, 2, 8], { grain: 'h' }),
    ]),
    // Grenade launcher: a fat drum behind a wide short barrel, a wooden stock.
    gun('grenade_launcher', [
        handle(),
        b('iron', [-3, -2, -6], [3, 4, 0]),
        b('iron', [-2, 0, -14], [2, 3, -6]),
        b('brass', [-2, 0, -15], [2, 3, -14]),
        b('planks', [-1, -2, 0], [1, 1, 8], { grain: 'h' }),
    ]),
    // Rocket launcher: a long tube carried on the shoulder, two grips under it.
    gun('rocket_launcher', [
        handle(),
        b('darkplanks', [-1, -4, -8], [1, 0, -6], { grain: 'v' }),
        b('iron', [-3, 0, -18], [3, 6, 10]),
        b('brass', [-3, 0, -19], [3, 6, -18]), b('brass', [-3, 0, 10], [3, 6, 11]),
        b('cloth', [-3, 2, -10], [3, 4, -6], { pal: 'red' }),
        b('iron', [-1, 6, -4], [1, 8, -2]),
    ]),
];

const PROJECTILES = [
    { name: 'spike', parts: [b('iron', [0, 0, -3], [1, 1, 3]), b('blade', [0, 0, -4], [1, 1, -3])] },
    { name: 'grenade', parts: [b('iron', [-2, -2, -2], [2, 2, 2]), b('brass', [-1, 2, -1], [1, 3, 1])] },
    { name: 'rocket', parts: [
        b('cloth', [-1, -1, -3], [1, 1, 4], { pal: 'red' }),
        b('brass', [-1, -1, -5], [1, 1, -3]),
        b('iron', [-2, 0, 3], [2, 1, 5]), b('iron', [0, -2, 3], [1, 2, 5]),
    ] },
];

const AMMO = [
    // Shells: a red box with a brass band and two shell ends on top.
    { name: 'shells', parts: [
        b('cloth', [-3, 0, -2], [3, 4, 2], { pal: 'red' }),
        b('brass', [-3, 4, -2], [3, 5, 2]),
        b('brass', [-2, 5, -1], [-1, 6, 0]), b('brass', [1, 5, -1], [2, 6, 0]),
    ] },
    // Spikes: a small iron-bound crate with spike tips showing.
    { name: 'spikes', parts: [
        b('planks', [-3, 0, -3], [3, 4, 3], { grain: 'h' }),
        b('iron', [-3, 4, -3], [3, 5, 3]),
        b('blade', [-2, 5, -1], [-1, 7, 0]), b('blade', [0, 5, 0], [1, 7, 1]), b('blade', [1, 5, -2], [2, 7, -1]),
    ] },
    // Rockets: a long dark crate with a red stripe.
    { name: 'rockets', parts: [
        b('darkplanks', [-5, 0, -3], [5, 5, 3], { grain: 'h' }),
        b('cloth', [-5, 2, -3], [5, 3, 3], { pal: 'red' }),
        b('iron', [-5, 5, -3], [5, 6, 3]),
    ] },
];

const built = [];
for (const spec of [...GUNS, ...PROJECTILES, ...AMMO]) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel(spec));
}
return built;
