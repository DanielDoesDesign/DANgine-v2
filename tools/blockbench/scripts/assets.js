// The DANgine prop set: 3D replacements for the 2D props plus world pieces, one art style.
// Run (hidden Blockbench, launch.ps1 -Hidden): node tools/blockbench/bb.mjs -f tools/blockbench/scripts/assets.js
// Only some: set globalThis.BB_ONLY = ['barrel', 'tree'] first (bb.mjs "globalThis.BB_ONLY=[...]").
//
// The style rules, shared by every model:
//  - cubes only, 16 units = 1 metre, and every cube edge is a whole number of units;
//  - 1 texel per unit: each face gets its own patch of the model's atlas, exactly its size,
//    so nothing is ever stretched (rotated cubes keep their sizes too);
//  - every patch is painted from one palette by a small set of material painters (planks, bark,
//    leaves, stone, metal, cloth...), with the same edge light/shade rule on every face.
// Output: game/sandbox/assets/models/bb/<name>.obj/.mtl/.png and tools/blockbench/models/<name>.bbmodel.
const OUT = 'C:/softdev/DANgine/game/sandbox/assets/models/bb';
const SRC = 'C:/softdev/DANgine/tools/blockbench/models';
const ONLY = globalThis.BB_ONLY || null;
const PAD = 1; // texels of edge copy around each patch (mipmaps)

// ---- palette: every colour in the set comes from here --------------------------------------
const PAL = {
    wood: [[74, 48, 30], [112, 74, 44], [146, 100, 60], [176, 128, 80]],
    darkwood: [[46, 30, 20], [70, 46, 30], [94, 64, 40], [118, 84, 54]],
    bark: [[44, 32, 24], [66, 48, 34], [90, 66, 46], [110, 84, 58]],
    deadwood: [[62, 56, 52], [88, 80, 72], [114, 104, 92], [140, 130, 116]],
    rings: [[96, 62, 36], [150, 108, 66], [184, 142, 92], [206, 168, 116]],
    leaves: [[30, 56, 32], [44, 80, 40], [64, 108, 50], [100, 140, 62]],
    stone: [[70, 70, 76], [104, 102, 104], [130, 126, 124], [158, 152, 144]],
    rock: [[66, 62, 60], [94, 90, 86], [120, 114, 106], [146, 138, 126]],
    moss: [[44, 66, 36], [62, 88, 46], [84, 110, 56], [110, 132, 66]],
    metal: [[38, 40, 46], [62, 64, 72], [92, 96, 104], [140, 144, 152]],
    steel: [[84, 90, 102], [130, 136, 148], [176, 182, 192], [226, 230, 238]],
    brass: [[110, 74, 26], [160, 116, 44], [210, 166, 76], [240, 212, 130]],
    leather: [[60, 38, 26], [94, 60, 38], [122, 82, 50], [146, 104, 66]],
    red: [[86, 24, 30], [130, 36, 40], [168, 58, 52], [200, 96, 76]],
    blue: [[30, 40, 80], [46, 62, 118], [72, 92, 152], [110, 130, 182]],
    green: [[30, 62, 40], [44, 88, 54], [66, 116, 70], [100, 146, 90]],
    ochre: [[110, 80, 28], [156, 116, 40], [196, 152, 60], [224, 188, 100]],
    hay: [[132, 100, 46], [170, 136, 66], [204, 170, 92], [228, 202, 128]],
    rope: [[100, 78, 48], [134, 108, 70], [164, 136, 92], [190, 164, 116]],
    glass: [[36, 56, 66], [62, 92, 104], [100, 140, 150], [190, 220, 220]],
    potion: [[100, 18, 36], [156, 30, 50], [210, 64, 80], [250, 170, 170]],
    void: [[6, 5, 8], [12, 10, 14], [20, 17, 22], [30, 26, 32]],
    screen: [[10, 36, 34], [20, 70, 62], [60, 170, 140], [170, 250, 220]],
    gem: [[18, 76, 108], [34, 132, 166], [90, 200, 220], [220, 252, 255]],
    flame: [[190, 60, 20], [232, 120, 34], [252, 186, 70], [255, 236, 150]],
    lamp: [[170, 110, 40], [220, 160, 60], [250, 210, 110], [255, 244, 190]],
    bone: [[150, 140, 116], [184, 174, 148], [212, 204, 178], [236, 230, 210]],
    cap: [[110, 22, 24], [158, 36, 32], [194, 56, 44], [222, 96, 74]],
    dirt: [[56, 40, 28], [78, 58, 40], [100, 76, 54], [120, 94, 68]],
    turf: [[40, 64, 32], [56, 86, 40], [76, 108, 50], [102, 128, 60]],
    reed: [[58, 82, 40], [82, 108, 50], [112, 134, 62], [146, 158, 84]],
    cattail: [[60, 38, 24], [84, 54, 32], [106, 70, 42], [128, 90, 56]],
    brew: [[40, 90, 34], [70, 140, 50], [120, 190, 70], [190, 236, 130]],
    water: [[30, 50, 70], [44, 72, 96], [70, 104, 128], [150, 190, 210]],
    ash: [[40, 38, 36], [60, 56, 52], [84, 78, 72], [120, 70, 40]],
    feather: [[150, 146, 136], [190, 186, 176], [222, 218, 208], [244, 242, 236]],
};

// ---- painters: (w, h, face, rnd, opt) -> rows of palette picks [palette, shade 0..3] or rgb ----
// shade() is the one rule for every face: a lighter top row and a darker bottom row on the sides,
// a soft dark rim on tops, for patches big enough to carry it.
const clamp = (v) => Math.max(0, Math.min(255, Math.round(v)));
const pick = (p, i) => PAL[p][Math.max(0, Math.min(3, i))];
const noisy = (rnd, base, spread = 1) => base + (rnd() < 0.18 * spread ? -1 : rnd() < 0.18 * spread ? 1 : 0);
const side = (f) => f !== 'up' && f !== 'down';

const PAINT = {
    // Boards: seams every 4 texels across the grain, streaks along it, a knot now and then.
    planks(w, h, f, rnd, o, pal = o.pal || 'wood') {
        const along = o.grain === 'v' ? 'v' : o.grain === 'h' ? 'h' : side(f) ? (h > w ? 'v' : 'h') : w >= h ? 'h' : 'v';
        const out = [];
        const off = Math.floor(rnd() * 4);
        for (let y = 0; y < h; y++) {
            const row = [];
            for (let x = 0; x < w; x++) {
                const a = along === 'h' ? x : y, b = along === 'h' ? y : x; // a: along the grain
                const board = Math.floor((b + off) / 4);
                const seam = (b + off) % 4 === 3;
                let s = seam ? 0 : 1 + ((board * 7 + Math.floor(a / 5)) % 3 === 0 ? 1 : 0);
                if (!seam && rnd() < 0.12) s = Math.max(1, s - 1);
                if (!seam && ((a + board * 3) % 9 === 0) && rnd() < 0.5) s = 2;
                row.push([pal, s]);
            }
            out.push(row);
        }
        if (w * h > 60 && rnd() < 0.7) { const kx = 1 + Math.floor(rnd() * (w - 2)), ky = 1 + Math.floor(rnd() * (h - 2)); out[ky][kx] = [pal, 0]; }
        return out;
    },
    darkplanks(w, h, f, rnd, o) { return PAINT.planks(w, h, f, rnd, o, 'darkwood'); },
    // Bark: vertical runs on the sides; end grain (rings) on tops.
    bark(w, h, f, rnd, o, pal = o.pal || 'bark') {
        if (!side(f) && !o.grain) return PAINT.rings(w, h, f, rnd, o);
        const vertical = o.grain !== 'h';
        const cols = [];
        const n = vertical ? w : h, len = vertical ? h : w;
        for (let i = 0; i < n; i++) {
            const col = [];
            let s = 1 + Math.floor(rnd() * 2);
            for (let j = 0; j < len; j++) { if (rnd() < 0.2) s = 1 + Math.floor(rnd() * 3) - (rnd() < 0.15 ? 1 : 0); col.push([pal, Math.max(0, Math.min(2, s))]); }
            cols.push(col);
        }
        return grid(w, h, (x, y) => (vertical ? cols[x][y] : cols[y][x]));
    },
    deadwood(w, h, f, rnd, o) { return PAINT.bark(w, h, f, rnd, o, 'deadwood'); },
    rings(w, h, f, rnd) {
        const cx = (w - 1) / 2, cy = (h - 1) / 2;
        return grid(w, h, (x, y) => {
            const edge = x === 0 || y === 0 || x === w - 1 || y === h - 1;
            if (edge && w > 2 && h > 2) return ['bark', 1];
            const r = Math.round(Math.max(Math.abs(x - cx), Math.abs(y - cy)) * 1.3);
            return ['rings', r % 2 ? 1 : 2 + (r === 0 ? 1 : 0)];
        });
    },
    // Leaves: clumps of three greens, lighter on top, darker underneath.
    leaves(w, h, f, rnd) {
        const lift = f === 'up' ? 1 : f === 'down' ? -1 : 0;
        return grid(w, h, (x, y) => {
            const r = rnd();
            let s = r < 0.22 ? 0 : r < 0.62 ? 1 : r < 0.9 ? 2 : 3;
            if (side(f) && y < 2 && s < 3 && rnd() < 0.4) s++;
            return ['leaves', Math.max(0, Math.min(3, s + lift))];
        });
    },
    // Dressed stone: courses 4 high, blocks 6..8 long, mortar lines, each block its own tone.
    stone(w, h, f, rnd, o) {
        const course = 4, tones = [];
        for (let i = 0; i < 64; i++) tones.push(1 + Math.floor(rnd() * 3) - (rnd() < 0.15 ? 1 : 0));
        return grid(w, h, (x, y) => {
            const row = Math.floor(y / course);
            const shift = row % 2 ? 4 : 0;
            const bx = Math.floor((x + shift) / 7);
            if (y % course === course - 1 || (x + shift) % 7 === 6) return ['stone', 0];
            const t = tones[(row * 5 + bx) % 64];
            return ['stone', Math.max(1, Math.min(3, noisy(rnd, t, 0.5)))];
        });
    },
    // Smooth cut stone (headstones, plinths): soft mottling only.
    ashlar(w, h, f, rnd) { return grid(w, h, () => ['stone', Math.max(1, Math.min(3, noisy(rnd, 2, 1.2)))]); },
    // Field rock: blotches 3 texels wide plus a crack or two.
    rock(w, h, f, rnd) {
        const bw = Math.ceil(w / 3) + 1, bh = Math.ceil(h / 3) + 1, blot = [];
        for (let i = 0; i < bw * bh; i++) blot.push(1 + Math.floor(rnd() * 3));
        const out = grid(w, h, (x, y) => ['rock', noisy(rnd, blot[Math.floor(y / 3) * bw + Math.floor(x / 3)], 0.8)]);
        for (let c = 0; c < Math.floor(w * h / 70); c++) {
            let x = Math.floor(rnd() * w), y = Math.floor(rnd() * h);
            for (let k = 0; k < 5 && x >= 0 && x < w && y >= 0 && y < h; k++) { out[y][x] = ['rock', 0]; x += rnd() < 0.5 ? 1 : 0; y += 1; }
        }
        return out;
    },
    moss(w, h, f, rnd) { return grid(w, h, () => ['moss', noisy(rnd, rnd() < 0.5 ? 1 : 2, 1.2)]); },
    // Metal: plain plate, a bright top edge, rivets in the corners of big plates.
    metal(w, h, f, rnd, o, pal = o.pal || 'metal') {
        const out = grid(w, h, (x, y) => [pal, noisy(rnd, 1, 0.5)]);
        if (side(f) && h >= 3) for (let x = 0; x < w; x++) out[0][x] = [pal, 2];
        if (w >= 6 && h >= 5) for (const [x, y] of [[1, 1], [w - 2, 1], [1, h - 2], [w - 2, h - 2]]) out[y][x] = [pal, 3];
        return out;
    },
    iron(w, h, f, rnd, o) { return PAINT.metal(w, h, f, rnd, { ...o, pal: 'metal' }); },
    brass(w, h, f, rnd, o) { return PAINT.metal(w, h, f, rnd, { ...o, pal: 'brass' }); },
    // Blades: bright steel with lit edges and a darker fuller down the middle of wide faces.
    blade(w, h, f, rnd) {
        const long = h >= w; // the edge runs along the longer side
        return grid(w, h, (x, y) => {
            const a = long ? x : y, n = long ? w : h;
            if (n >= 2 && (a === 0 || a === n - 1)) return ['steel', 3];
            if (n >= 3 && a === Math.floor(n / 2)) return ['steel', 1];
            return ['steel', rnd() < 0.1 ? 1 : 2];
        });
    },
    // A dark opening: near-black, a touch lighter at the top where light falls in.
    void(w, h, f, rnd) { return grid(w, h, (x, y) => ['void', y < 2 ? 2 : y < h * 0.3 ? 1 : 0]); },
    // A rune screen: dark glass with rows of glowing glyphs and a bright rim.
    screen(w, h, f, rnd) {
        if (f !== 'south') return grid(w, h, () => ['screen', 0]);
        return grid(w, h, (x, y) => {
            if (x === 0 || y === 0 || x === w - 1 || y === h - 1) return ['screen', 2];
            if (y % 2 === 0 && rnd() < 0.55) return ['screen', rnd() < 0.3 ? 3 : 2];
            return ['screen', rnd() < 0.15 ? 1 : 0];
        });
    },
    leather(w, h, f, rnd) {
        const out = grid(w, h, () => ['leather', noisy(rnd, 1, 1)]);
        if (w >= 4 && h >= 6) for (let y = 1; y < h - 1; y += 2) { out[y][0] = ['leather', 3]; out[y][w - 1] = ['leather', 3]; } // stitching
        return out;
    },
    // Woven cloth: a faint two-tone weave.
    cloth(w, h, f, rnd, o) { const p = o.pal || 'red'; return grid(w, h, (x, y) => [p, ((x + y) % 2 ? 1 : 2) - (rnd() < 0.08 ? 1 : 0)]); },
    // A banner face: weave, a gold border and a diamond.
    banner(w, h, f, rnd, o) {
        if (f !== 'south' && f !== 'north') return PAINT.cloth(w, h, f, rnd, o);
        const out = PAINT.cloth(w, h, f, rnd, o), cx = (w - 1) / 2, cy = h * 0.45;
        return out.map((row, y) => row.map((c, x) => {
            if (x === 1 || x === w - 2 || y === 1) return ['brass', 2];
            if (Math.abs(x - cx) + Math.abs(y - cy) * 0.8 <= 3.2) return ['brass', Math.abs(x - cx) + Math.abs(y - cy) < 1.5 ? 3 : 2];
            return c;
        }));
    },
    // Book spines: a colour, two bands, a title dash.
    book(w, h, f, rnd, o) {
        const p = o.pal || 'red';
        if (f !== 'south') return grid(w, h, (x, y) => (f === 'up' || f === 'down' ? ['bone', 2 - (x % 2)] : [p, 1]));
        return grid(w, h, (x, y) => (y === 1 || y === h - 2 ? ['brass', 2] : [p, y === 0 ? 2 : 1 + (x === 0 ? 1 : 0)]));
    },
    // Straw: streaks along the bale.
    hay(w, h, f, rnd) {
        const horiz = f === 'east' || f === 'west' ? false : true;
        const streak = [];
        for (let i = 0; i < 64; i++) streak.push(1 + Math.floor(rnd() * 3));
        return grid(w, h, (x, y) => ['hay', (rnd() < 0.15 ? -1 : 0) + streak[(horiz ? y : x) % 64] + (rnd() < 0.1 ? 1 : 0)]);
    },
    rope(w, h, f, rnd) { return grid(w, h, (x, y) => ['rope', (x + y) % 3 === 0 ? 0 : 2]); },
    // See-through things: a body colour, a bright glint top-left, darker low down.
    glassy(w, h, f, rnd, o) {
        const p = o.pal || 'glass';
        return grid(w, h, (x, y) => {
            if (x === 0 && y === 0 && w > 1 && h > 1) return [p, 3];
            if (x === 1 && y === 1 && w > 3 && h > 3) return [p, 3];
            return [p, y >= h - 1 && h > 2 ? 0 : y > h / 2 ? 1 : 2];
        });
    },
    glass(w, h, f, rnd, o) { return PAINT.glassy(w, h, f, rnd, { pal: 'glass' }); },
    potion(w, h, f, rnd, o) { return PAINT.glassy(w, h, f, rnd, { pal: 'potion' }); },
    gem(w, h, f, rnd) { return grid(w, h, (x, y) => ['gem', x + y === 0 ? 3 : (x + y) % 3 === 0 ? 2 : x > y ? 1 : 2]); },
    lamp(w, h, f, rnd) { return grid(w, h, (x, y) => ['lamp', y === 0 ? 1 : x === 0 || x === w - 1 ? 2 : 3]); },
    brew(w, h, f, rnd) { return grid(w, h, () => ['brew', rnd() < 0.15 ? 3 : rnd() < 0.5 ? 2 : 1]); },
    water(w, h, f, rnd) { return grid(w, h, (x, y) => ['water', (x + 2 * y) % 5 === 0 ? 3 : rnd() < 0.4 ? 2 : 1]); },
    // Fire: red at the root, yellow at the tips, a flicker of brighter texels.
    flame(w, h, f, rnd) { return grid(w, h, (x, y) => ['flame', Math.min(3, Math.floor((h - y) / Math.max(1, h) * 3.2) + (rnd() < 0.15 ? 1 : 0))]); },
    ash(w, h, f, rnd) { return grid(w, h, () => ['ash', rnd() < 0.08 ? 3 : noisy(rnd, 1, 1.5)]); },
    bone(w, h, f, rnd) { return grid(w, h, () => ['bone', noisy(rnd, 2, 0.8)]); },
    // Toadstool cap: red with pale spots; gills underneath.
    cap(w, h, f, rnd) {
        if (f === 'down') return grid(w, h, (x, y) => ['bone', (x + y) % 2 ? 0 : 1]);
        return grid(w, h, (x, y) => (((x * 7 + y * 13) % 11 === 0 && x % 2 === 0) || rnd() < 0.03 ? ['bone', 3] : ['cap', noisy(rnd, 1, 1)]));
    },
    dirt(w, h, f, rnd) { return grid(w, h, () => ['dirt', noisy(rnd, 1, 1.4)]); },
    // Turf: grass on top, a fringe of grass over dirt on the sides.
    turf(w, h, f, rnd) {
        if (f === 'up') return grid(w, h, () => ['turf', noisy(rnd, 2, 1.2)]);
        return grid(w, h, (x, y) => (y === 0 || (y === 1 && rnd() < 0.4) ? ['turf', 1] : ['dirt', noisy(rnd, 1, 1)]));
    },
    reed(w, h, f, rnd) { return grid(w, h, (x, y) => ['reed', y < h * 0.3 ? 3 : y < h * 0.7 ? 2 : 1]); },
    cattail(w, h, f, rnd) { return grid(w, h, () => ['cattail', noisy(rnd, 1, 1)]); },
    feather(w, h, f, rnd) { return grid(w, h, (x, y) => ['feather', y === 0 ? 3 : 2 - (x % 2)]); },
    berry(w, h) { return grid(w, h, () => ['red', 3]); },
    // Signboard: planks with a line of dark "letters".
    sign(w, h, f, rnd, o) {
        const out = PAINT.planks(w, h, f, rnd, { grain: 'h' });
        if (f === 'south' && h >= 3) for (let x = 2; x < w - 2; x++) if (rnd() < 0.7) out[Math.floor(h / 2)][x] = ['darkwood', 0];
        return out;
    },
    // Headstone front: smooth stone with a carved cross.
    headstone(w, h, f, rnd) {
        const out = PAINT.ashlar(w, h, f, rnd);
        if (f !== 'south') return out;
        const cx = Math.floor(w / 2);
        for (let y = 2; y < Math.min(h - 2, 10); y++) out[y][cx] = ['stone', 0];
        for (let x = cx - 2; x <= cx + 2; x++) if (out[4]) out[4][x] = ['stone', 0];
        return out;
    },
};
function grid(w, h, fn) { const out = []; for (let y = 0; y < h; y++) { const r = []; for (let x = 0; x < w; x++) r.push(fn(x, y)); out.push(r); } return out; }

function shadeEdges(px, w, h, f) {
    if (w < 4 || h < 4) return px;
    return px.map((row, y) => row.map((c, x) => {
        let k = 1;
        if (side(f)) { if (y === 0) k = 1.1; else if (y === h - 1) k = 0.8; else if (x === 0 || x === w - 1) k = 0.92; }
        else if (x === 0 || y === 0 || x === w - 1 || y === h - 1) k = 0.88;
        return [clamp(c[0] * k), clamp(c[1] * k), clamp(c[2] * k)];
    }));
}

// ---- model building --------------------------------------------------------------------------
const FACES = ['north', 'south', 'east', 'west', 'up', 'down'];
function faceSize(d, f) { return f === 'north' || f === 'south' ? [d[0], d[1]] : f === 'east' || f === 'west' ? [d[2], d[1]] : [d[0], d[2]]; }
function hashStr(s) { let h = 2166136261; for (const ch of s) h = Math.imul(h ^ ch.charCodeAt(0), 16777619); return h >>> 0; }
function rng(seed) { let s = seed % 2147483647 || 1; return () => ((s = (s * 16807) % 2147483647) / 2147483647); }

// b(material, from, to, opts): one cube. opts: rot [x,y,z] degrees about origin (default: cube centre),
// faces {face: material} overrides, grain 'h'|'v', pal (palette for cloth/metal/books), open [faces to skip].
const b = (mat, from, to, o = {}) => ({ mat, from, to, ...o });

async function buildModel(spec) {
    newProject(Formats.free);
    Project.name = spec.name;
    // 1. Patches: one per visible face, exactly the face's size.
    const patches = [];
    spec.parts.forEach((p, i) => {
        const d = [0, 1, 2].map((k) => p.to[k] - p.from[k]);
        d.forEach((v) => { if (Math.abs(v - Math.round(v)) > 1e-6 || v <= 0) throw new Error(`${spec.name} part ${i}: size ${d}`); });
        p.dims = d.map(Math.round);
        p.faceList = FACES.filter((f) => !(p.open || []).includes(f) && !(f === 'down' && p.from[1] === 0 && !p.rot));
        for (const f of p.faceList) {
            const [w, h] = faceSize(p.dims, f);
            patches.push({ part: i, face: f, w, h, pw: w + 2 * PAD, ph: h + 2 * PAD });
        }
    });
    // 2. Shelf-pack into the narrowest power-of-two atlas that stays at most twice as tall as wide.
    const order = [...patches].sort((a, z) => z.ph - a.ph || z.pw - a.pw);
    let W = 16, H;
    for (;; W *= 2) {
        let x = 0, y = 0, shelf = 0, ok = true;
        for (const q of order) {
            if (q.pw > W) { ok = false; break; }
            if (x + q.pw > W) { x = 0; y += shelf; shelf = 0; }
            q.x = x; q.y = y; x += q.pw; shelf = Math.max(shelf, q.ph);
        }
        if (!ok) continue;
        H = 16; while (H < y + shelf) H *= 2;
        if (H <= W * 2) break;
    }
    // 3. Paint every patch (plus its padding) into the atlas.
    const canvas = document.createElement('canvas');
    canvas.width = W; canvas.height = H;
    const g = canvas.getContext('2d');
    const img = g.createImageData(W, H);
    for (const q of patches) {
        const p = spec.parts[q.part];
        const mat = (p.faces && p.faces[q.face]) || p.mat;
        const painter = PAINT[mat];
        if (!painter) throw new Error(`${spec.name}: no painter '${mat}'`);
        const rnd = rng(hashStr(`${spec.name}/${q.part}/${q.face}`));
        let px = painter(q.w, q.h, q.face, rnd, p).map((row) => row.map((c) => (typeof c[0] === 'string' ? pick(c[0], c[1]) : c)));
        px = shadeEdges(px, q.w, q.h, q.face);
        for (let y = -PAD; y < q.h + PAD; y++) for (let x = -PAD; x < q.w + PAD; x++) {
            const c = px[Math.max(0, Math.min(q.h - 1, y))][Math.max(0, Math.min(q.w - 1, x))];
            const o = ((q.y + PAD + y) * W + (q.x + PAD + x)) * 4;
            img.data[o] = c[0]; img.data[o + 1] = c[1]; img.data[o + 2] = c[2]; img.data[o + 3] = 255;
        }
    }
    g.putImageData(img, 0, 0);
    Project.texture_width = W; Project.texture_height = H;
    const atlas = canvas.toDataURL('image/png');
    const tex = new Texture({ name: `${spec.name}.png` }).fromDataURL(atlas).add(false);
    if ('uv_width' in tex) { tex.uv_width = W; tex.uv_height = H; }
    // 4. Cubes, each face mapped 1:1 onto its patch.
    spec.parts.forEach((p, i) => {
        const centre = [0, 1, 2].map((k) => (p.from[k] + p.to[k]) / 2);
        const cube = new Cube({ name: p.name || p.mat, from: p.from, to: p.to, origin: p.origin || centre, rotation: p.rot || [0, 0, 0] }).init();
        cube.applyTexture(tex, true);
        for (const f of FACES) {
            const q = patches.find((z) => z.part === i && z.face === f);
            if (!q) { cube.faces[f].texture = null; continue; }
            cube.faces[f].uv = [q.x + PAD, q.y + PAD, q.x + PAD + q.w, q.y + PAD + q.h];
        }
    });
    Canvas.updateAll();
    Codecs.project.write(Codecs.project.compile(), `${SRC}/${spec.name}.bbmodel`);
    // obj + mtl + png side by side (the exporter splits the path on '\', so give it a Windows path).
    Codecs.obj.write(null, `${OUT}/${spec.name}.obj`.replaceAll('/', '\\'));
    const result = { name: spec.name, cubes: spec.parts.length, atlas: `${W}x${H}` };
    Project.saved = true;
    await Project.close(true);
    return result;
}

// ---- the set -------------------------------------------------------------------------------
// +z (south) is the front: the side a prefab shows at yaw 0 (locks, carvings, signs, books face it).
const R = (n, f) => Array.from({ length: n }, (_, i) => f(i)).flat();
const SPECS = [
    // ---- replacements for the 2D props ----
    { name: 'barrel', parts: [
        b('planks', [-6, 0, -6], [6, 4, 6], { grain: 'v' }),
        b('planks', [-7, 4, -7], [7, 14, 7], { grain: 'v' }),
        b('planks', [-6, 14, -6], [6, 18, 6], { grain: 'v', faces: { up: 'darkplanks' } }),
        b('iron', [-7, 1, -7], [7, 2, 7]), b('iron', [-7, 16, -7], [7, 17, 7]),
        b('iron', [-8, 5, -8], [8, 6, 8]), b('iron', [-8, 12, -8], [8, 13, 8]),
    ] },
    { name: 'tree', parts: [
        b('bark', [-3, 0, -3], [3, 40, 3]),
        b('bark', [-5, 0, -2], [5, 3, 2]), b('bark', [-2, 0, -5], [2, 3, 5]),
        b('bark', [2, 26, -1], [12, 28, 1], { rot: [0, 0, 30], origin: [2, 26, 0], grain: 'h' }),
        b('leaves', [-18, 34, -18], [18, 50, 18]),
        b('leaves', [-14, 50, -14], [14, 61, 14]),
        b('leaves', [-8, 61, -8], [8, 68, 8]),
        b('leaves', [14, 37, -8], [22, 47, 6]), b('leaves', [-22, 39, -4], [-14, 49, 10]),
        b('leaves', [-6, 39, 14], [8, 49, 22]), b('leaves', [-4, 36, -22], [10, 46, -14]),
        b('leaves', [6, 52, 6], [16, 58, 16]), b('leaves', [-16, 51, -10], [-8, 57, 0]),
    ] },
    { name: 'dead_tree', parts: [
        b('deadwood', [-3, 0, -3], [3, 46, 3]),
        b('deadwood', [-5, 0, -2], [5, 2, 2]), b('deadwood', [-2, 0, -5], [2, 2, 5]),
        b('deadwood', [-2, 46, -2], [2, 58, 2], { rot: [0, 0, -14], origin: [0, 46, 0] }),
        b('deadwood', [-1, 30, -1], [1, 48, 1], { rot: [0, 0, -40], origin: [0, 30, 0] }),
        b('deadwood', [-1, 36, -1], [1, 52, 1], { rot: [0, 0, 42], origin: [0, 36, 0] }),
        b('deadwood', [-1, 22, -1], [1, 36, 1], { rot: [38, 0, 0], origin: [0, 22, 0] }),
        b('deadwood', [-1, 40, -1], [1, 50, 1], { rot: [-36, 0, 0], origin: [0, 40, 0] }),
        b('deadwood', [-1, 52, -1], [0, 60, 0], { rot: [0, 0, 30], origin: [0, 52, 0] }),
    ] },
    { name: 'rock', parts: [
        b('rock', [-10, 0, -8], [10, 10, 8]),
        b('rock', [-7, 10, -6], [6, 16, 5]),
        b('rock', [6, 0, -4], [14, 6, 6]), b('rock', [-14, 0, 2], [-8, 4, 8]),
        b('moss', [-6, 16, -5], [2, 17, 2]), b('moss', [-10, 10, -8], [-3, 11, -1]),
    ] },
    { name: 'grave', parts: [
        b('ashlar', [-7, 0, -9], [7, 2, -3]),
        b('ashlar', [-5, 2, -8], [5, 16, -4], { faces: { south: 'headstone' } }),
        b('ashlar', [-4, 16, -8], [4, 18, -4]), b('ashlar', [-2, 18, -8], [2, 19, -4]),
        b('turf', [-5, 0, -3], [5, 2, 9]),
        b('moss', [-7, 2, -9], [-4, 3, -8]),
    ] },
    { name: 'pillar', parts: [
        b('ashlar', [-7, 0, -7], [7, 4, 7]), b('ashlar', [-6, 4, -6], [6, 6, 6]),
        b('stone', [-5, 6, -5], [5, 34, 5]),
        b('ashlar', [-6, 34, -6], [6, 36, 6]), b('ashlar', [-7, 36, -7], [7, 40, 7]),
        b('moss', [-7, 4, 3], [-4, 5, 7]),
    ] },
    { name: 'reeds', parts: [
        ...[[-5, -3, 18], [-2, 2, 22], [1, -4, 15], [4, 1, 20], [-6, 4, 12], [6, -2, 16], [0, 0, 24], [-3, -6, 14], [3, 5, 17], [7, 4, 11], [-8, -1, 10]]
            .flatMap(([x, z, hh], i) => [b('reed', [x, 0, z], [x + 1, hh, z + 1]), ...(i % 2 === 0 ? [b('cattail', [x - 0.5, hh - 6, z - 0.5], [x + 1.5, hh - 1, z + 1.5])] : [])]),
        b('reed', [-1, 0, 3], [0, 12, 4], { rot: [0, 0, 24], origin: [-0.5, 0, 3.5] }),
        b('reed', [2, 0, -1], [3, 13, 0], { rot: [-22, 0, 0], origin: [2.5, 0, -0.5] }),
        b('reed', [-4, 0, 0], [-3, 11, 1], { rot: [18, 0, -10], origin: [-3.5, 0, 0.5] }),
    ] },
    { name: 'gem', parts: [
        b('gem', [-2, 2, -2], [2, 6, 2], { rot: [0, 45, 0] }),
        b('gem', [-1.5, 2.5, -1.5], [1.5, 5.5, 1.5]),
        b('gem', [-1, 6, -1], [1, 8, 1], { rot: [0, 45, 0] }), b('gem', [-1, 0, -1], [1, 2, 1], { rot: [0, 45, 0] }),
    ] },
    { name: 'potion', parts: [
        b('potion', [-2, 0, -2], [2, 5, 2]),
        b('glass', [-1.5, 5, -1.5], [1.5, 6, 1.5]), b('glass', [-1, 6, -1], [1, 8, 1]),
        b('planks', [-1, 8, -1], [1, 9, 1]),
        b('cloth', [-2.5, 2, -2.5], [2.5, 3, 2.5], { pal: 'ochre' }),
    ] },
    { name: 'quiver', parts: [
        ...[b('leather', [-2, 0, -2], [2, 11, 2]), b('brass', [-2.5, 2, -2.5], [2.5, 3, 2.5]), b('brass', [-2.5, 8, -2.5], [2.5, 9, 2.5]),
            b('planks', [-1.5, 11, -1], [-0.5, 15, 0]), b('planks', [0.5, 11, 0], [1.5, 16, 1]), b('planks', [-0.5, 11, 1], [0.5, 14, 2]),
            b('feather', [-1.5, 15, -1.5], [-0.5, 18, 0.5]), b('feather', [0.5, 16, -0.5], [1.5, 19, 1.5]), b('feather', [-0.5, 14, 0.5], [0.5, 17, 2.5])]
            .map((p) => ({ ...p, rot: [14, 0, 8], origin: [0, 0, 0] })),
    ] },
    { name: 'chest', parts: [
        b('planks', [-7, 0, -5], [7, 8, 5], { grain: 'h' }),
        b('darkplanks', [-7, 8, -5], [7, 12, 5], { grain: 'h' }),
        b('iron', [-6, 0, -6], [-4, 13, 6]), b('iron', [4, 0, -6], [6, 13, 6]),
        b('brass', [-1, 6, 5], [1, 9, 6]),
    ] },
    // ---- world pieces ----
    { name: 'crate', parts: [
        b('planks', [-6, 1, -6], [6, 13, 6], { grain: 'h' }),
        ...R(4, (i) => { const x = i % 2 ? 5 : -7, z = i < 2 ? -7 : 5; return [b('darkplanks', [x, 0, z], [x + 2, 14, z + 2])]; }),
        ...R(4, (i) => { const y = i % 2 ? 12 : 0, z = i < 2 ? -7 : 5; return [b('darkplanks', [-5, y, z], [5, y + 2, z + 2])]; }),
        ...R(4, (i) => { const y = i % 2 ? 12 : 0, x = i < 2 ? -7 : 5; return [b('darkplanks', [x, y, -5], [x + 2, y + 2, 5])]; }),
    ] },
    { name: 'fence', parts: [
        b('darkplanks', [-15, 0, -1.5], [-12, 18, 1.5]), b('darkplanks', [12, 0, -1.5], [15, 18, 1.5]),
        b('darkplanks', [-15.5, 18, -2], [-11.5, 19, 2]), b('darkplanks', [11.5, 18, -2], [15.5, 19, 2]),
        b('planks', [-12, 6, -1], [12, 9, 1], { grain: 'h' }), b('planks', [-12, 13, -1], [12, 16, 1], { grain: 'h' }),
    ] },
    { name: 'cart', parts: [
        b('planks', [-10, 8, -14], [10, 10, 14], { grain: 'h' }),
        b('planks', [-11, 8, -14], [-10, 16, 14], { grain: 'h' }), b('planks', [10, 8, -14], [11, 16, 14], { grain: 'h' }),
        b('planks', [-10, 10, 13], [10, 16, 14], { grain: 'h' }), b('planks', [-10, 10, -14], [10, 15, -13], { grain: 'h' }),
        b('iron', [-14, 6, -1], [14, 8, 1]),
        ...[-14, 12].flatMap((x) => [
            b('darkplanks', [x, 0, -4], [x + 2, 14, 4]), b('darkplanks', [x, 2, 4], [x + 2, 12, 6]), b('darkplanks', [x, 2, -6], [x + 2, 12, -4]),
            b('darkplanks', [x, 4, 6], [x + 2, 10, 7]), b('darkplanks', [x, 4, -7], [x + 2, 10, -6]),
            b('iron', [x < 0 ? x - 1 : x + 2, 5, -2], [x < 0 ? x : x + 3, 9, 2]),
        ]),
        b('planks', [-8, 9, -28], [-6, 11, -14], { grain: 'h' }), b('planks', [6, 9, -28], [8, 11, -14], { grain: 'h' }),
        b('hay', [-9, 10, -2], [9, 15, 12]),
        b('planks', [-4, 10, -12], [4, 14, -4], { faces: { up: 'darkplanks' } }),
    ] },
    { name: 'lamppost', parts: [
        b('ashlar', [-4, 0, -4], [4, 3, 4]),
        b('iron', [-1, 3, -1], [1, 44, 1]), b('iron', [-2, 3, -2], [2, 6, 2]),
        b('iron', [1, 42, -1], [10, 44, 1]),
        b('iron', [7.5, 38, -0.5], [8.5, 42, 0.5]),
        b('iron', [5, 37, -3], [11, 38, 3]), b('lamp', [6, 31, -2], [10, 37, 2]), b('iron', [5, 30, -3], [11, 31, 3]),
        b('iron', [7, 38, -1], [9, 39, 1]),
    ] },
    { name: 'signpost', parts: [
        b('darkplanks', [-1.5, 0, -1.5], [1.5, 32, 1.5]), b('darkplanks', [-2, 32, -2], [2, 33, 2]),
        b('sign', [-3, 23, 1.5], [15, 28, 2.5]), b('planks', [15, 24, 1.5], [17, 27, 2.5], { grain: 'h' }),
        b('sign', [-15, 16, 1.5], [3, 21, 2.5], { rot: [0, -12, 0], origin: [0, 18, 2] }),
        b('planks', [-17, 17, 1.5], [-15, 20, 2.5], { rot: [0, -12, 0], origin: [0, 18, 2], grain: 'h' }),
        b('turf', [-4, 0, -4], [4, 1, 4]),
    ] },
    { name: 'campfire', parts: [
        b('ash', [-5, 0, -5], [5, 1, 5]),
        ...R(8, (i) => { const a = (i * Math.PI) / 4, x = Math.round(Math.cos(a) * 8), z = Math.round(Math.sin(a) * 8); return [b('rock', [x - 2, 0, z - 2], [x + 2, 3, z + 2], { rot: [0, i * 45 + 10, 0] })]; }),
        b('bark', [-1.5, 1, -7], [1.5, 4, 7], { rot: [0, 45, 0], grain: 'h' }),
        b('bark', [-1.5, 1, -7], [1.5, 4, 7], { rot: [0, -45, 0], grain: 'h' }),
        ...[[20, 0], [-20, 0], [0, 20], [0, -20]].map(([rx, rz], i) => {
            const x = rz ? (rz > 0 ? 4 : -4) : 0, z = rx ? (rx > 0 ? -4 : 4) : 0;
            return b('bark', [x - 1, 0, z - 1], [x + 1, 13, z + 1], { rot: [rx, 0, rz], origin: [x, 0, z] });
        }),
        b('flame', [-3, 2, -3], [3, 7, 3], { rot: [0, 45, 0] }),
        b('flame', [-2, 6, -2], [2, 11, 2]), b('flame', [-1, 10, -1], [1, 14, 1], { rot: [0, 45, 0] }),
    ] },
    { name: 'bench', parts: [
        b('planks', [-14, 8, -4], [14, 10, 4], { grain: 'h' }),
        b('darkplanks', [-12, 0, -3], [-10, 8, 3]), b('darkplanks', [10, 0, -3], [12, 8, 3]),
        b('darkplanks', [-10, 3, -1], [10, 5, 1]),
        b('darkplanks', [-12, 10, -4], [-10, 20, -3]), b('darkplanks', [10, 10, -4], [12, 20, -3]),
        b('planks', [-14, 14, -5], [14, 19, -4], { grain: 'h' }),
    ] },
    { name: 'table', parts: [
        b('planks', [-12, 14, -8], [12, 16, 8], { grain: 'h' }),
        b('darkplanks', [-10, 11, -6], [10, 14, 6]),
        ...[[-11, -7], [9, -7], [-11, 5], [9, 5]].map(([x, z]) => b('darkplanks', [x, 0, z], [x + 2, 11, z + 2])),
        b('iron', [-6, 16, -2], [-2, 17, 2]),
        b('planks', [2, 16, -4], [5, 20, -1], { grain: 'v' }), b('planks', [5, 17, -3], [6, 19, -2]),
        b('bone', [6, 16, 3], [7, 20, 4]), b('flame', [6, 20, 3], [7, 22, 4]),
    ] },
    { name: 'anvil', parts: [
        b('bark', [-6, 0, -6], [6, 8, 6]),
        b('iron', [-5, 8, -3], [5, 10, 3]), b('iron', [-3, 10, -2], [3, 13, 2]),
        b('iron', [-7, 13, -3], [7, 17, 3]),
        b('iron', [7, 14, -1.5], [11, 16, 1.5]), b('iron', [11, 14.5, -0.5], [13, 15.5, 0.5]),
        b('darkplanks', [-6, 17, 0], [2, 18, 1], { grain: 'h' }), b('iron', [-8, 17, -1], [-5, 19, 2]),
    ] },
    { name: 'haybale', parts: [
        b('hay', [-10, 0, -7], [10, 12, 7]),
        b('rope', [-5, 0, -8], [-4, 13, 8]), b('rope', [4, 0, -8], [5, 13, 8]),
        b('hay', [-3, 12, -3], [4, 13, 2]),
    ] },
    { name: 'bush', parts: [
        b('leaves', [-9, 0, -8], [9, 10, 8]), b('leaves', [-6, 10, -5], [5, 15, 6]),
        b('leaves', [5, 2, -10], [11, 9, -3]), b('leaves', [-12, 1, 1], [-6, 8, 7]),
        ...[[9, 6, -2], [4, 9, 8], [-3, 13, 6], [-9, 5, -5], [2, 15, -1], [-12, 4, 3]].map(([x, y, z]) => b('berry', [x, y, z], [x + 1, y + 1, z + 1])),
    ] },
    { name: 'mushroom', parts: [
        b('bone', [-3, 0, -3], [3, 12, 3]), b('bone', [-4, 8, -4], [4, 9, 4]),
        b('cap', [-9, 12, -9], [9, 17, 9]), b('cap', [-6, 17, -6], [6, 19, 6]),
        b('bone', [8, 0, 4], [10, 4, 6]), b('cap', [7, 4, 3], [11, 6, 7]),
        b('bone', [-11, 0, -7], [-10, 3, -6]), b('cap', [-12, 3, -8], [-9, 4, -5]),
    ] },
    { name: 'logpile', parts: [
        ...[[-8, 0, 0], [-4, 0, 1], [0, 0, -1], [4, 0, 0], [-6, 4, 1], [-2, 4, 0], [2, 4, -1], [-4, 8, 0], [0, 8, 1], [-2, 12, 0]]
            .map(([x, y, dz]) => b('bark', [x, y, -10 + dz], [x + 4, y + 4, 10 + dz], { grain: 'h', faces: { north: 'rings', south: 'rings' } })),
    ] },
    { name: 'cauldron', parts: [
        ...[[-6, -6], [4, -6], [-6, 4], [4, 4]].map(([x, z]) => b('iron', [x, 0, z], [x + 2, 3, z + 2])),
        b('iron', [-7, 3, -7], [7, 12, 7]),
        b('iron', [-8, 12, -8], [8, 14, -6]), b('iron', [-8, 12, 6], [8, 14, 8]),
        b('iron', [-8, 12, -6], [-6, 14, 6]), b('iron', [6, 12, -6], [8, 14, 6]),
        b('brew', [-6, 12, -6], [6, 13, 6]),
        b('brew', [2, 13, -2], [3, 14, -1]), b('brew', [-3, 13, 1], [-1, 14, 3]),
    ] },
    { name: 'bookshelf', parts: [
        b('planks', [-12, 0, -4], [-10, 32, 4]), b('planks', [10, 0, -4], [12, 32, 4]),
        b('planks', [-12, 32, -4], [12, 34, 4], { grain: 'h' }), b('darkplanks', [-10, 0, -4], [10, 32, -3]),
        b('planks', [-10, 0, -3], [10, 2, 4], { grain: 'h' }), b('planks', [-10, 11, -3], [10, 12, 4], { grain: 'h' }),
        b('planks', [-10, 21, -3], [10, 22, 4], { grain: 'h' }),
        ...(() => {
            const rnd = rng(77), out = [], pals = ['red', 'blue', 'green', 'leather', 'ochre'];
            for (const y0 of [2, 12, 22]) {
                for (let x = -10; x < 10;) {
                    const w = Math.min(10 - x, 1 + Math.floor(rnd() * 3)), hh = Math.min(y0 === 22 ? 9 : 8, 5 + Math.floor(rnd() * 4));
                    if (rnd() < 0.12 && x > -9) { x += 1; continue; } // a gap
                    out.push(b('book', [x, y0, -3], [x + w, y0 + hh, 2], { pal: pals[Math.floor(rnd() * pals.length)] }));
                    x += w;
                }
            }
            return out;
        })(),
    ] },
    { name: 'banner', parts: [
        b('darkplanks', [-1, 0, -1], [1, 42, 1]), b('brass', [-1.5, 42, -1.5], [1.5, 44, 1.5]),
        b('darkplanks', [-9, 37, 1], [9, 39, 3], { grain: 'h' }),
        b('banner', [-7, 15, 1], [7, 37, 2], { pal: 'red' }),
        b('cloth', [-7, 11, 1], [-1, 15, 2], { pal: 'red' }), b('cloth', [1, 11, 1], [7, 15, 2], { pal: 'red' }),
        b('turf', [-4, 0, -4], [4, 1, 4]),
    ] },
    { name: 'bucket', parts: [
        b('planks', [-4, 0, -4], [4, 7, 4], { grain: 'v', faces: { up: 'water' } }),
        b('iron', [-4.5, 1, -4.5], [4.5, 2, 4.5]), b('iron', [-4.5, 5, -4.5], [4.5, 6, 4.5]),
        b('iron', [-5, 6, -0.5], [-4, 11, 0.5]), b('iron', [4, 6, -0.5], [5, 11, 0.5]), b('iron', [-5, 11, -0.5], [5, 12, 0.5]),
    ] },
    // ---- weapons: the grip is at the origin, blades point up +y (bow string and arrow fletching: +z) ----
    { name: 'dagger', parts: [
        b('brass', [-1, -3, -1], [1, -2, 1]), b('leather', [-1, -2, -1], [1, 1, 1]),
        b('brass', [-2.5, 1, -1], [2.5, 2, 1]),
        b('blade', [-1, 2, -0.5], [1, 7, 0.5]), b('blade', [-0.5, 7, -0.5], [0.5, 8, 0.5]),
    ] },
    { name: 'sword', parts: [
        b('brass', [-1.5, -5, -1.5], [1.5, -3, 1.5]), b('leather', [-1, -3, -1], [1, 2, 1]),
        b('brass', [-3.5, 2, -1], [3.5, 3, 1]), b('brass', [-1.5, 1, -1.5], [1.5, 2, 1.5]),
        b('blade', [-1.5, 3, -0.5], [1.5, 13, 0.5]),
        b('blade', [-1, 13, -0.5], [1, 14, 0.5]), b('blade', [-0.5, 14, -0.5], [0.5, 15, 0.5]),
    ] },
    { name: 'axe', parts: [
        b('planks', [-1, -6, -1], [1, 12, 1], { grain: 'v' }), b('leather', [-1.5, -6, -1.5], [1.5, -1, 1.5]),
        b('iron', [-1.5, 8, -1.5], [1.5, 12, 1.5]), b('iron', [-3.5, 9, -1], [-1.5, 11, 1]),
        b('iron', [1, 7, -0.5], [5, 13, 0.5]), b('blade', [5, 6, -0.5], [6, 14, 0.5]),
    ] },
    { name: 'hammer', parts: [
        b('planks', [-1, -6, -1], [1, 10, 1], { grain: 'v' }), b('leather', [-1.5, -6, -1.5], [1.5, -1, 1.5]),
        b('brass', [-1.5, 9, -1.5], [1.5, 10, 1.5]),
        b('iron', [-5, 10, -2.5], [5, 15, 2.5]),
        b('blade', [-6, 10.5, -2], [-5, 14.5, 2]), b('blade', [5, 10.5, -2], [6, 14.5, 2]),
    ] },
    { name: 'bow', parts: [
        b('darkplanks', [-1, -3, -1], [1, 3, 1]), b('leather', [-1.5, -2, -1.5], [1.5, 1, 1.5]),
        ...[1, -1].flatMap((sgn) => [[3, 7, -1], [7, 10, 0], [10, 12, 1], [12, 13, 2]].map(([y0, y1, z0]) => {
            const lo = sgn > 0 ? y0 : -y1, hi = sgn > 0 ? y1 : -y0;
            return b('planks', [-0.5, lo, z0], [0.5, hi, z0 + 2], { grain: 'v' });
        })),
        b('rope', [-0.5, -12, 4], [0.5, 12, 5]),
    ] },
    { name: 'arrow', parts: [ // flies tip first along -z, centred on the origin
        b('planks', [-0.5, -0.5, -5], [0.5, 0.5, 6], { grain: 'h' }),
        b('iron', [-1, -1, -7], [1, 1, -5]), b('blade', [-0.5, -0.5, -8], [0.5, 0.5, -7]),
        b('feather', [-0.5, -1.5, 3], [0.5, 1.5, 6]), b('feather', [-1.5, -0.5, 3], [1.5, 0.5, 6]),
    ] },
    // ---- dungeon gates (backs at z = 0 against the wall, fronts toward +z) ----
    { name: 'dungeon_gate', parts: [
        b('stone', [-22, 0, 0], [-16, 48, 8]), b('stone', [16, 0, 0], [22, 48, 8]),
        b('stone', [-22, 48, 0], [22, 56, 8]), b('ashlar', [-24, 56, 0], [24, 58, 9]),
        b('ashlar', [-23, 0, 8], [-15, 3, 10]), b('ashlar', [15, 0, 8], [23, 3, 10]),
        b('void', [-16, 0, 0], [16, 48, 1]),
        ...[-14, -10, -6, -2, 2, 6, 10, 14].flatMap((x) => [b('iron', [x - 0.5, 36, 3], [x + 0.5, 48, 4]), b('iron', [x - 0.5, 35, 3], [x + 0.5, 36, 4])]),
        b('iron', [-16, 44, 2], [16, 45, 4]), b('iron', [-16, 38, 2], [16, 39, 4]),
        b('brass', [-8, 50, 8], [8, 54, 9]),
        b('ashlar', [-18, 0, 8], [18, 2, 13]),
        ...[-19, 19].flatMap((x) => [b('iron', [x - 1.5, 28, 8], [x + 1.5, 30, 12]), b('iron', [x - 1, 30, 10], [x + 1, 31, 12]),
                                     b('flame', [x - 1, 31, 10], [x + 1, 35, 12])]),
        b('moss', [-22, 0, 7], [-17, 6, 8]), b('moss', [18, 40, 7], [22, 47, 8]),
    ] },
    { name: 'gate_panel', parts: [
        b('iron', [-3, 0, 0], [3, 2, 3]), b('iron', [-1, 2, 0.5], [1, 14, 2.5]),
        b('iron', [-7, 14, 0], [7, 32, 3]),
        b('brass', [-7, 31, 3], [7, 32, 4]), b('brass', [-7, 14, 3], [7, 15, 4]),
        b('brass', [-7, 15, 3], [-6, 31, 4]), b('brass', [6, 15, 3], [7, 31, 4]),
        b('screen', [-5, 23, 3], [5, 30, 4]),
        b('brass', [-6, 17, 3], [6, 18, 4]),
        b('iron', [-3, 32, 0], [3, 33, 2]),
    ] },
    { name: 'gate_button', parts: [ // centred on its own origin, back at z = 0
        b('iron', [-1.5, -1.5, 0], [1.5, 1.5, 1]), b('brass', [-1, -1, 1], [1, 1, 2]),
    ] },
    { name: 'gate_lamp', parts: [
        b('iron', [-2, 0, 0], [2, 1, 2]), b('lamp', [-1.5, 1, 0], [1.5, 4, 2]), b('iron', [-2, 4, 0], [2, 5, 2]),
    ] },
];

const built = [];
for (const spec of SPECS) {
    if (ONLY && !ONLY.includes(spec.name)) continue;
    built.push(await buildModel(spec));
}
return built;
