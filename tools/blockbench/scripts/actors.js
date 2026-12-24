// Cutscene actors: one blocky humanoid rig (about 1.8 m), its clips, the NPC variants that share
// both, and a few cutscene props. Same style rules as assets.js (cubes, 16 units = 1 m, 1 texel
// per unit, one palette); the actors add skin, hair and robe colours taken from the NPC sprites.
// Run (hidden Blockbench, launch.ps1 -Hidden): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/actors.js
// Only some: globalThis.BB_ONLY = ['actor_elder', 'door'] first.
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png/.bbmodel and tools/blockbench/models/<name>.bbmodel.
//
// The rig (front = +z, feet on y = 0, the character's left = +x):
//   root (0,0,0) > body (hips, 0,12,0) > head (neck, 0,22,0), arm_l / arm_r (shoulders, +-5.5,21,0),
//   leg_l / leg_r (hips, +-2,12,0); arm_r > hand_r (wrist, -5.5,13,0): props held in the right hand
//   go there (the hand's centre is 1 unit below the wrist).
// Rotation signs (Blockbench's): x < 0 swings a limb forward, x > 0 tips the head down (nod),
// y > 0 turns toward the character's left, z < 0 lifts the right arm out sideways.
// Legs hang from the body, so a clip that tilts the body subtracts the tilt from the legs.
// @include lib.js

// ---- colours from the NPC sprites (game/sandbox/assets/textures/*.png) ------------------------
Object.assign(PAL, {
    skin: [[140, 98, 72], [176, 136, 104], [196, 160, 130], [222, 190, 160]],
    greenskin: [[78, 92, 64], [105, 118, 91], [150, 170, 130], [180, 198, 160]],
    robe_grey: [[56, 56, 66], [70, 70, 82], [110, 110, 124], [150, 150, 164]],
    robe_green: [[40, 46, 28], [52, 60, 36], [78, 88, 52], [104, 112, 70]],
    robe_purple: [[28, 22, 36], [36, 30, 44], [58, 46, 70], [80, 64, 96]],
    hair_white: [[150, 150, 146], [196, 196, 190], [214, 214, 208], [236, 236, 230]],
    hair_brown: [[40, 26, 18], [62, 40, 26], [86, 58, 36], [112, 78, 48]],
    hair_grey: [[84, 78, 70], [116, 108, 94], [140, 132, 116], [170, 162, 144]],
    hair_black: [[16, 12, 20], [28, 24, 34], [44, 38, 52], [62, 54, 72]],
    hair_blond: [[120, 88, 40], [160, 124, 60], [196, 160, 86], [222, 194, 120]],
});
const EYE = [16, 12, 10];

// ---- actor painters (part options: skinPal, hairPal, pal, belt, trim) --------------------------
Object.assign(PAINT, {
    skin(w, h, f, rnd, o) { const p = o.skinPal || 'skin'; return grid(w, h, () => [p, noisy(rnd, 2, 0.6)]); },
    // The face: hairline, brows, eyes, nose, mouth, on a 6 x 7 head front.
    face(w, h, f, rnd, o) {
        const s = o.skinPal || 'skin', hp = o.hairPal || 'hair_brown', cx = Math.floor(w / 2);
        return grid(w, h, (x, y) => {
            if (y === 0 || (y === 1 && (x === 0 || x === w - 1))) return [hp, y === 0 ? 2 : 1];
            if (y === 2 && (x === cx - 2 || x === cx + 1)) return [hp, 1];                // brows
            if (y === 3 && (x === cx - 2 || x === cx + 1)) return o.eyePal ? [o.eyePal, 3] : EYE;
            if (y === 4 && (x === cx - 1 || x === cx)) return [s, 1];                    // nose shadow
            if (y === 5 && (x === cx - 1 || x === cx)) return [s, 0];                    // mouth
            return [s, y === 1 ? 3 : 2];
        });
    },
    hair(w, h, f, rnd, o) {
        const p = o.hairPal || 'hair_brown', streak = [];
        for (let i = 0; i < 64; i++) streak.push(1 + Math.floor(rnd() * 3));
        return grid(w, h, (x, y) => [p, Math.min(3, streak[x % 64] + (y === 0 && side(f) ? 1 : 0))]);
    },
    // Back of the head: hair, a strip of neck at the bottom.
    hairback(w, h, f, rnd, o) { const hair = PAINT.hair(w, h, f, rnd, o); hair[h - 1] = hair[h - 1].map(() => [o.skinPal || 'skin', 1]); return hair; },
    // Sides: hair on top and toward the back, an ear in the middle. East faces have the back on
    // the right (high u), west faces on the left.
    headside(w, h, f, rnd, o) {
        const hair = PAINT.hair(w, h, f, rnd, o), s = o.skinPal || 'skin';
        return grid(w, h, (x, y) => {
            const back = f === 'east' ? x >= w - 2 : x <= 1;
            if (y <= 1 || (back && y < h - 1)) return hair[y][x];
            if (y === 3 && x === Math.floor(w / 2)) return [s, 1];                     // ear
            return [s, 2];
        });
    },
    beard(w, h, f, rnd, o) {
        const p = o.hairPal || 'hair_white';
        return grid(w, h, (x, y) => (y === h - 1 && (x === 0 || x === w - 1) ? [p, 0] : [p, (x + y) % 3 === 0 ? 1 : 2 + (y === 0 ? 1 : 0)]));
    },
    // Tunic: weave, a dark collar on the front, a leather belt two rows from the bottom.
    tunic(w, h, f, rnd, o) {
        const out = PAINT.cloth(w, h, f, rnd, o);
        if (side(f) && h >= 6 && o.belt !== false) {
            for (let x = 0; x < w; x++) out[h - 3][x] = ['leather', 1];
            if (f === 'south') out[h - 3][Math.floor(w / 2)] = ['brass', 2];
        }
        if (f === 'south' && h >= 6) for (let x = Math.floor(w / 2) - 1; x <= Math.floor(w / 2); x++) out[0][x] = [o.pal || 'red', 0];
        return out;
    },
    // Robe: soft vertical folds, a pale hem (or a rope belt with o.belt on the torso).
    robe(w, h, f, rnd, o) {
        const p = o.pal || 'robe_grey';
        const out = grid(w, h, (x, y) => [p, (x % 3 === 1 ? 1 : 2) - (rnd() < 0.06 ? 1 : 0)]);
        if (!side(f)) return grid(w, h, () => [p, 1]);
        if (o.trim && h >= 3) for (let x = 0; x < w; x++) out[h - 1][x] = [p, 3];
        if (o.belt && h >= 6) for (let x = 0; x < w; x++) out[h - 3][x] = ['rope', (x % 2) + 1];
        return out;
    },
    // Chain mail: offset rows of rings.
    mail(w, h, f, rnd) { return grid(w, h, (x, y) => ['steel', (x + (y % 2)) % 2 ? 1 : 2]); },
    boot(w, h, f, rnd) { return grid(w, h, (x, y) => (f === 'down' ? ['darkwood', 0] : ['leather', side(f) && y === 0 && h > 1 ? 2 : noisy(rnd, 1, 0.6)])); },
    // Witch hat: the body colour with a band along the bottom of each side.
    hat(w, h, f, rnd, o) {
        const p = o.pal || 'robe_purple';
        return grid(w, h, (x, y) => (side(f) && o.band && y === h - 1 ? [o.band, 2] : [p, (x + y) % 4 === 0 ? 1 : 2]));
    },
});

// ---- the rig --------------------------------------------------------------------------------
const BONES = [
    { name: 'root', origin: [0, 0, 0] },
    { name: 'body', origin: [0, 12, 0], parent: 'root' },
    { name: 'head', origin: [0, 22, 0], parent: 'body' },
    { name: 'arm_l', origin: [5.5, 21, 0], parent: 'body' },
    { name: 'arm_r', origin: [-5.5, 21, 0], parent: 'body' },
    { name: 'hand_r', origin: [-5.5, 13, 0], parent: 'arm_r' },
    { name: 'leg_l', origin: [2, 12, 0], parent: 'body' },
    { name: 'leg_r', origin: [-2, 12, 0], parent: 'body' },
];

// v: { skin, hair, top: [material, palette], sleeve, legs, robe (legs are robe halves + a hip
// skirt), extra: parts added by the variant }.
function actorParts(v) {
    const look = { skinPal: v.skin || 'skin', hairPal: v.hair || 'hair_brown' };
    const [topMat, topPal] = v.top, [sleeveMat, sleevePal] = v.sleeve || v.top, [legMat, legPal] = v.legs;
    const legTop = v.robe ? 1 : 2; // robes reach down to the boots
    const parts = [
        b('skin', [-3, 22, -3], [3, 29, 3], { bone: 'head', name: 'head', ...look,
            faces: { south: 'face', up: 'hair', north: 'hairback', east: 'headside', west: 'headside' }, eyePal: v.eyes }),
        b(topMat, [-4, 12, -2], [4, 22, 2], { bone: 'body', name: 'torso', pal: topPal, belt: v.belt }),
        b(sleeveMat, [4, 13, -1.5], [7, 22, 1.5], { bone: 'arm_l', name: 'sleeve_l', pal: sleevePal }),
        b('skin', [4, 11, -1.5], [7, 13, 1.5], { bone: 'arm_l', name: 'hand_l', ...look }),
        b(sleeveMat, [-7, 13, -1.5], [-4, 22, 1.5], { bone: 'arm_r', name: 'sleeve_r', pal: sleevePal }),
        b('skin', [-7, 11, -1.5], [-4, 13, 1.5], { bone: 'hand_r', name: 'hand_r', ...look }),
        // Soles keep their down face (rot set): they show when kneeling, sitting and lying.
        ...[['leg_l', 0, 4], ['leg_r', -4, 0]].flatMap(([bone, x0, x1]) => [
            b(legMat, [x0, legTop, -2], [x1, 12, 2], { bone, name: `${bone}_leg`, pal: legPal, trim: v.robe }),
            b('boot', [x0, 0, -2], [x1, legTop, 3], { bone, name: `${bone}_boot`, rot: [0, 0, 0] }),
        ]),
    ];
    if (v.robe) parts.push(b('robe', [-5, 8, -3], [5, 12, 3], { bone: 'body', name: 'skirt', pal: legPal }));
    return parts.concat(v.extra || []);
}

// A hood around the head (open at the front), 1 unit thick.
const hood = (pal) => [
    b('robe', [-4, 29, -4], [4, 30, 4], { bone: 'head', name: 'hood_top', pal }),
    b('robe', [-4, 21, -4], [-3, 29, 4], { bone: 'head', name: 'hood_r', pal }),
    b('robe', [3, 21, -4], [4, 29, 4], { bone: 'head', name: 'hood_l', pal }),
    b('robe', [-3, 21, -4], [3, 29, -3], { bone: 'head', name: 'hood_back', pal }),
];

const VARIANTS = {
    // A plain villager: ochre tunic, brown hair, leather trousers.
    actor: { top: ['tunic', 'ochre'], legs: ['cloth', 'leather'] },
    // The player seen from outside: blond, blue tunic, a red cape and leather bracers.
    actor_hero: { hair: 'hair_blond', top: ['tunic', 'blue'], legs: ['cloth', 'leather'], extra: [
        b('cloth', [-4, 11, -3], [4, 22, -2], { bone: 'body', name: 'cape', pal: 'red' }),
        b('leather', [3.5, 13, -2], [7.5, 15, 2], { bone: 'arm_l', name: 'bracer_l' }),
        b('leather', [-7.5, 13, -2], [-3.5, 15, 2], { bone: 'arm_r', name: 'bracer_r' }),
    ] },
    // Town guard: mail, red tabard with brass trim, an iron helmet with a nose guard.
    actor_guard: { top: ['mail'], legs: ['cloth', 'leather'], extra: [
        b('cloth', [-3, 13, 2], [3, 21, 3], { bone: 'body', name: 'tabard', pal: 'red' }),
        b('brass', [-4.5, 12, -2.5], [4.5, 13, 2.5], { bone: 'body', name: 'belt' }),
        b('iron', [-3.5, 26, -3.5], [3.5, 30, 3.5], { bone: 'head', name: 'helmet' }),
        b('iron', [-0.5, 23, 3], [0.5, 26, 4], { bone: 'head', name: 'nose_guard' }),
        b('iron', [-8, 20, -2], [-4, 23, 2], { bone: 'arm_r', name: 'pauldron_r' }),
        b('iron', [4, 20, -2], [8, 23, 2], { bone: 'arm_l', name: 'pauldron_l' }),
    ] },
    // The village elder (elder.png): grey robe, white hair and a long white beard, rope belt.
    actor_elder: { hair: 'hair_white', top: ['robe', 'robe_grey'], legs: ['robe', 'robe_grey'], belt: true, robe: true, extra: [
        b('beard', [-3, 16, 3], [3, 24, 4], { bone: 'head', name: 'beard', hairPal: 'hair_white' }),
        b('beard', [-2, 24, 3], [2, 25, 4], { bone: 'head', name: 'moustache', hairPal: 'hair_white' }),
    ] },
    // The hermit (hermit.png): mossy green hooded robe, a short grey-brown beard.
    actor_hermit: { hair: 'hair_grey', top: ['robe', 'robe_green'], legs: ['robe', 'robe_green'], belt: true, robe: true, extra: [
        ...hood('robe_green'),
        b('beard', [-2, 19, 3], [2, 24, 4], { bone: 'head', name: 'beard', hairPal: 'hair_grey' }),
    ] },
    // The witch (witch.png): purple robe, green skin, black hair, a tall pointed hat.
    actor_witch: { skin: 'greenskin', hair: 'hair_black', top: ['robe', 'robe_purple'], legs: ['robe', 'robe_purple'], robe: true, extra: [
        b('hair', [-4, 20, -3], [-3, 28, 3], { bone: 'head', name: 'hair_r', hairPal: 'hair_black' }),
        b('hair', [3, 20, -3], [4, 28, 3], { bone: 'head', name: 'hair_l', hairPal: 'hair_black' }),
        b('hair', [-3, 20, -4], [3, 28, -3], { bone: 'head', name: 'hair_back', hairPal: 'hair_black' }),
        b('hat', [-6, 29, -6], [6, 30, 6], { bone: 'head', name: 'hat_brim', pal: 'robe_purple' }),
        b('hat', [-3, 30, -3], [3, 34, 3], { bone: 'head', name: 'hat_crown', pal: 'robe_purple', band: 'green' }),
        b('hat', [-2, 34, -2], [2, 37, 2], { bone: 'head', name: 'hat_cone', pal: 'robe_purple', rot: [-10, 0, 0], origin: [0, 34, 0] }),
        b('hat', [-1, 36, -2], [1, 39, 0], { bone: 'head', name: 'hat_tip', pal: 'robe_purple', rot: [-30, 0, 0], origin: [0, 36, -1] }),
    ] },
};

// ---- clips ----------------------------------------------------------------------------------
// Loops use catmullrom (smooth through every key); one-shots and holds use bezier keys (Blockbench's
// default handles: flat tangents, so every pose eases in and out). Keys: [time, [x, y, z]].
const C = (keys) => ({ ease: 'catmullrom', keys });
const E = (keys) => ({ ease: 'bezier', keys });
const X = (deg) => [deg, 0, 0], Y = (deg) => [0, deg, 0], Z = (deg) => [0, 0, deg], P = (y, z = 0) => [0, y, z];
const ZERO = [0, 0, 0];

const CLIPS = [
    // Breathing: shoulders and head rise and settle, arms drift out a little.
    { name: 'idle', length: 2.4, loop: 'loop', bones: {
        head: { rot: C([[0, ZERO], [1.2, X(-3)], [2.4, ZERO]]), pos: C([[0, ZERO], [1.2, P(0.5)], [2.4, ZERO]]) },
        arm_l: { rot: C([[0, Z(2)], [1.2, Z(5)], [2.4, Z(2)]]), pos: C([[0, ZERO], [1.2, P(0.5)], [2.4, ZERO]]) },
        arm_r: { rot: C([[0, Z(-2)], [1.2, Z(-5)], [2.4, Z(-2)]]), pos: C([[0, ZERO], [1.2, P(0.5)], [2.4, ZERO]]) },
    } },
    // Walk (about 1.2 m/s at 1x): legs +-25 degrees, opposite arms, the body dips at each contact so
    // the feet stay on the ground. Contacts: left foot at 0.25, right at 0.75.
    { name: 'walk', length: 1.0, loop: 'loop', events: [[0.25, 'step left'], [0.75, 'step right']], bones: {
        root: { pos: C([[0, ZERO], [0.25, P(-1)], [0.5, ZERO], [0.75, P(-1)], [1.0, ZERO]]) },
        leg_l: { rot: C([[0, ZERO], [0.25, X(-25)], [0.5, ZERO], [0.75, X(25)], [1.0, ZERO]]) },
        leg_r: { rot: C([[0, ZERO], [0.25, X(25)], [0.5, ZERO], [0.75, X(-25)], [1.0, ZERO]]) },
        arm_l: { rot: C([[0, Z(3)], [0.25, [20, 0, 3]], [0.5, Z(3)], [0.75, [-20, 0, 3]], [1.0, Z(3)]]) },
        arm_r: { rot: C([[0, Z(-3)], [0.25, [-20, 0, -3]], [0.5, Z(-3)], [0.75, [20, 0, -3]], [1.0, Z(-3)]]) },
        head: { rot: C([[0, ZERO], [0.25, [2, 3, 0]], [0.5, ZERO], [0.75, [2, -3, 0]], [1.0, ZERO]]) },
    } },
    // Run (about 3.5 m/s): body leaning in, big strides, airborne between contacts (0.15, 0.45).
    { name: 'run', length: 0.6, loop: 'loop', events: [[0.15, 'step left'], [0.45, 'step right']], bones: {
        root: { pos: C([[0, P(0.5)], [0.15, P(-2)], [0.3, P(0.5)], [0.45, P(-2)], [0.6, P(0.5)]]) },
        body: { rot: C([[0, X(12)], [0.15, [12, 6, 0]], [0.3, X(12)], [0.45, [12, -6, 0]], [0.6, X(12)]]) },
        head: { rot: C([[0, X(-10)], [0.15, [-10, -6, 0]], [0.3, X(-10)], [0.45, [-10, 6, 0]], [0.6, X(-10)]]) },
        leg_l: { rot: C([[0, X(-12)], [0.15, X(-52)], [0.3, X(-12)], [0.45, X(28)], [0.6, X(-12)]]) },
        leg_r: { rot: C([[0, X(-12)], [0.15, X(28)], [0.3, X(-12)], [0.45, X(-52)], [0.6, X(-12)]]) },
        arm_l: { rot: C([[0, Z(8)], [0.15, [45, 0, 8]], [0.3, Z(8)], [0.45, [-55, 0, 8]], [0.6, Z(8)]]) },
        arm_r: { rot: C([[0, Z(-8)], [0.15, [-55, 0, -8]], [0.3, Z(-8)], [0.45, [45, 0, -8]], [0.6, Z(-8)]]) },
    } },
    // Talking: the right hand gestures, the left follows a little, the head bobs and turns.
    { name: 'talk', length: 2.0, loop: 'loop', bones: {
        arm_r: { rot: C([[0, [-20, 0, -5]], [0.5, [-48, 10, -12]], [0.9, [-28, 0, -6]], [1.4, [-52, -8, -14]], [2.0, [-20, 0, -5]]]) },
        hand_r: { rot: C([[0, ZERO], [0.5, Z(-20)], [0.9, ZERO], [1.4, Z(15)], [2.0, ZERO]]) },
        arm_l: { rot: C([[0, [-10, 0, 4]], [0.7, [-24, 0, 8]], [1.3, [-12, 0, 4]], [2.0, [-10, 0, 4]]]) },
        head: { rot: C([[0, ZERO], [0.35, [5, 6, 0]], [0.8, [-2, 0, 0]], [1.25, [6, -5, 2]], [1.7, [-1, 0, 0]], [2.0, ZERO]]) },
    } },
    // Wave: the right arm goes up and out, three waves, back down.
    { name: 'wave', length: 1.6, loop: 'once', bones: {
        arm_r: { rot: E([[0, ZERO], [0.25, [0, 0, -165]], [0.45, [0, 0, -140]], [0.65, [0, 0, -165]], [0.85, [0, 0, -140]], [1.05, [0, 0, -165]], [1.25, [0, 0, -150]], [1.6, ZERO]]) },
        hand_r: { rot: E([[0, ZERO], [0.25, Z(15)], [0.45, Z(-20)], [0.65, Z(15)], [0.85, Z(-20)], [1.05, Z(15)], [1.25, ZERO], [1.6, ZERO]]) },
        head: { rot: E([[0, ZERO], [0.3, [-4, 0, 5]], [1.25, [-4, 0, 5]], [1.6, ZERO]]) },
        body: { rot: E([[0, ZERO], [0.3, Z(3)], [1.25, Z(3)], [1.6, ZERO]]) },
        leg_l: { rot: E([[0, ZERO], [0.3, Z(-3)], [1.25, Z(-3)], [1.6, ZERO]]) },
        leg_r: { rot: E([[0, ZERO], [0.3, Z(-3)], [1.25, Z(-3)], [1.6, ZERO]]) },
    } },
    // Point straight ahead with the right arm (overshoots and settles), hold, lower.
    { name: 'point', length: 1.4, loop: 'once', bones: {
        arm_r: { rot: E([[0, ZERO], [0.25, X(-95)], [0.35, X(-88)], [1.0, X(-88)], [1.4, ZERO]]) },
        hand_r: { rot: E([[0, ZERO], [0.25, X(-10)], [1.0, X(-10)], [1.4, ZERO]]) },
        head: { rot: E([[0, ZERO], [0.3, X(-4)], [1.0, X(-4)], [1.4, ZERO]]) },
        arm_l: { rot: E([[0, ZERO], [0.3, X(10)], [1.0, X(10)], [1.4, ZERO]]) },
    } },
    { name: 'nod', length: 0.8, loop: 'once', bones: {
        head: { rot: E([[0, ZERO], [0.2, X(18)], [0.38, X(-3)], [0.55, X(12)], [0.8, ZERO]]) },
    } },
    { name: 'shake_head', length: 1.0, loop: 'once', bones: {
        head: { rot: C([[0, ZERO], [0.17, Y(25)], [0.4, Y(-25)], [0.62, Y(20)], [0.82, Y(-10)], [1.0, ZERO]]) },
    } },
    // Down on the right knee, left foot planted ahead, right hand on the left knee. Holds.
    { name: 'kneel', length: 1.0, loop: 'hold', bones: {
        root: { pos: E([[0, ZERO], [0.4, P(-2)], [1.0, P(-6)]]) },
        body: { rot: E([[0, ZERO], [0.5, X(15)], [1.0, X(8)]]) },
        leg_l: { rot: E([[0, ZERO], [0.5, X(-45)], [1.0, X(-68)]]) },
        leg_r: { rot: E([[0, ZERO], [0.5, X(10)], [1.0, X(67)]]) },
        arm_r: { rot: E([[0, ZERO], [0.6, [-40, 0, 10]], [1.0, [-45, 0, 12]]]) },
        arm_l: { rot: E([[0, ZERO], [1.0, [-10, 0, 6]]]) },
        head: { rot: E([[0, ZERO], [0.5, X(10)], [1.0, X(4)]]) },
    } },
    // Sit on the ground, legs out in front, hands in the lap (benches: legs out too). Holds.
    { name: 'sit', length: 1.0, loop: 'hold', bones: {
        root: { pos: E([[0, ZERO], [0.5, P(-4)], [1.0, P(-10)]]) },
        body: { rot: E([[0, ZERO], [0.5, X(25)], [1.0, X(-4)]]) },
        leg_l: { rot: E([[0, ZERO], [0.5, X(-70)], [1.0, X(-86)]]) },
        leg_r: { rot: E([[0, ZERO], [0.5, X(-70)], [1.0, X(-86)]]) },
        arm_l: { rot: E([[0, ZERO], [0.5, X(-40)], [1.0, [-35, 0, -8]]]) },
        arm_r: { rot: E([[0, ZERO], [0.5, X(-40)], [1.0, [-35, 0, 8]]]) },
        head: { rot: E([[0, ZERO], [0.5, X(10)], [1.0, X(-2)]]) },
    } },
    // Look left, then right, back to the front.
    { name: 'look_around', length: 2.4, loop: 'once', bones: {
        head: { rot: E([[0, ZERO], [0.45, [-4, 45, 0]], [1.0, [-4, 45, 0]], [1.45, [-4, -45, 0]], [2.0, [-4, -45, 0]], [2.4, ZERO]]) },
        body: { rot: E([[0, ZERO], [0.5, Y(10)], [1.0, Y(10)], [1.5, Y(-10)], [2.0, Y(-10)], [2.4, ZERO]]) },
    } },
    // Knocked over backwards: a stagger, arms fly up, lands on the back with a small bounce. Holds
    // (lying down) until get_up.
    { name: 'fall', length: 1.0, loop: 'hold', bones: {
        root: { rot: E([[0, ZERO], [0.2, X(-12)], [0.6, X(-90)], [0.72, X(-84)], [0.85, X(-90)], [1.0, X(-90)]]),
                pos: E([[0, ZERO], [0.2, P(0, -1)], [0.6, P(3, -3)], [0.72, P(3.5, -3)], [0.85, P(3, -3)], [1.0, P(3, -3)]]) },
        arm_l: { rot: E([[0, ZERO], [0.2, [-70, 0, 20]], [0.6, [-30, 0, 40]], [1.0, [-10, 0, 45]]]) },
        arm_r: { rot: E([[0, ZERO], [0.2, [-70, 0, -20]], [0.6, [-30, 0, -40]], [1.0, [-10, 0, -45]]]) },
        leg_l: { rot: E([[0, ZERO], [0.2, X(-20)], [0.6, [-10, 0, 6]], [1.0, Z(8)]]) },
        leg_r: { rot: E([[0, ZERO], [0.6, Z(-4)], [1.0, Z(-8)]]) },
        head: { rot: E([[0, ZERO], [0.2, X(15)], [0.6, X(20)], [0.72, X(-5)], [1.0, ZERO]]) },
    } },
    // From fall's last pose: sit up, lean over the legs, stand.
    { name: 'get_up', length: 1.6, loop: 'once', bones: {
        root: { rot: E([[0, X(-90)], [0.5, ZERO], [1.6, ZERO]]), pos: E([[0, P(3, -3)], [0.5, P(-10)], [1.0, P(-5)], [1.6, ZERO]]) },
        body: { rot: E([[0, ZERO], [0.5, X(10)], [1.0, X(30)], [1.6, ZERO]]) },
        leg_l: { rot: E([[0, Z(8)], [0.5, X(-96)], [1.0, X(-75)], [1.6, ZERO]]) },
        leg_r: { rot: E([[0, Z(-8)], [0.5, X(-96)], [1.0, X(-75)], [1.6, ZERO]]) },
        arm_l: { rot: E([[0, [-10, 0, 45]], [0.5, [20, 0, 10]], [1.0, X(-45)], [1.6, ZERO]]) },
        arm_r: { rot: E([[0, [-10, 0, -45]], [0.5, [20, 0, -10]], [1.0, X(-45)], [1.6, ZERO]]) },
        head: { rot: E([[0, ZERO], [0.5, X(10)], [1.0, X(-10)], [1.6, ZERO]]) },
    } },
];

// ---- cutscene props: static cubes under one bone `root` (its origin is the prop's pivot) -------
const PROPS = [
    // A plank door, 1 x 2 m, centred on x; root pivots on the hinge (left edge seen from the front),
    // so turning root about y opens it.
    { name: 'door', bones: [{ name: 'root', origin: [-8, 0, 0] }], parts: [
        b('planks', [-8, 0, -1], [8, 32, 1], { grain: 'v', rot: [0, 0, 0] }),
        b('iron', [-8, 4, 1], [6, 6, 2]), b('iron', [-8, 26, 1], [6, 28, 2]),
        b('iron', [-8, 4, -2], [6, 6, -1]), b('iron', [-8, 26, -2], [6, 28, -1]),
        b('brass', [4, 15, 1], [6, 17, 3]), b('brass', [4, 15, -3], [6, 17, -1]),
    ] },
    // A hand lantern: the origin is the handle, the lantern hangs below it (hold it from hand_r).
    { name: 'lantern', bones: [{ name: 'root', origin: [0, 0, 0] }], parts: [
        b('iron', [-0.5, -1, -0.5], [0.5, 0, 0.5]), b('iron', [-2, -2, -0.5], [2, -1, 0.5]),
        b('iron', [-3, -3, -3], [3, -2, 3]),
        b('lamp', [-2, -8, -2], [2, -3, 2]),
        ...[[-3, -3], [2, -3], [-3, 2], [2, 2]].map(([x, z]) => b('iron', [x, -8, z], [x + 1, -3, z + 1])),
        b('iron', [-3, -9, -3], [3, -8, 3]),
    ] },
    // A walking staff (the elder's and the hermit's): the origin is the grip, 2 m tall.
    { name: 'staff', bones: [{ name: 'root', origin: [0, 0, 0] }], parts: [
        b('planks', [-0.5, -12, -0.5], [0.5, 16, 0.5], { grain: 'v' }),
        b('leather', [-1, -2, -1], [1, 2, 1]),
        b('darkplanks', [-1, 16, -1], [1, 19, 1]), b('darkplanks', [1, 18, -0.5], [2, 20, 0.5]),
    ] },
];

const built = [];
for (const [name, v] of Object.entries(VARIANTS)) {
    if (ONLY && !ONLY.includes(name)) continue;
    built.push(await buildModel({ name, bones: BONES, parts: actorParts(v), clips: CLIPS, save: [`${OUT}/${name}.bbmodel`] }));
}
for (const spec of PROPS) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel({ ...spec, parts: spec.parts.map((p) => ({ bone: 'root', ...p })), save: [`${OUT}/${spec.name}.bbmodel`] }));
}
return built;
