// A little stone watchtower, built cube by cube with a slow turntable camera, for watching.
// Run: node tools/blockbench/bb.mjs -f tools/blockbench/scripts/tower.js
// Hidden window (launch.ps1 -Hidden): no animation, build at full speed.
const SILENT = globalThis.BB_SILENT === true || document.hidden;
const STEP_MS = SILENT ? 0 : 120;
const sleep = (ms) => (ms > 0 ? new Promise((r) => setTimeout(r, ms)) : Promise.resolve());
const MATERIALS = {
    stone: [128, 126, 120], stone2: [112, 110, 106], stone3: [146, 142, 134], mortar: [70, 68, 66],
    wood: [128, 88, 50], darkwood: [74, 50, 30], roof: [120, 52, 40], roof2: [96, 40, 32],
    banner: [170, 40, 44], gold: [236, 190, 80], glass: [30, 36, 52], moss: [70, 96, 52],
};
const NAMES = Object.keys(MATERIALS);
function paletteDataURL() {
    const c = document.createElement('canvas');
    c.width = c.height = 32;
    const g = c.getContext('2d');
    let seed = 11;
    const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
    NAMES.forEach((name, i) => {
        const [r, gr, b] = MATERIALS[name];
        const sx = (i % 4) * 8, sy = Math.floor(i / 4) * 8;
        for (let y = 0; y < 8; y++) for (let x = 0; x < 8; x++) {
            let k = 1 + (rnd() - 0.5) * 0.2;
            if (x === 0 || y === 0) k *= 1.15;
            if (x === 7 || y === 7) k *= 0.75;
            const f = (v) => Math.max(0, Math.min(255, Math.round(v * k)));
            g.fillStyle = `rgb(${f(r)},${f(gr)},${f(b)})`;
            g.fillRect(sx + x, sy + y, 1, 1);
        }
    });
    return c.toDataURL('image/png');
}
const swatch = (n) => { const i = NAMES.indexOf(n); return [(i % 4) * 8, Math.floor(i / 4) * 8]; };

newProject(Formats.free);
Project.name = 'watchtower';
Project.texture_width = Project.texture_height = 32;
const tex = new Texture({ name: 'watchtower.png' }).fromDataURL(paletteDataURL()).add(false);
const preview = Preview.selected;
try { preview.loadAnglePreset({ projection: 'perspective', position: [70, 46, 70], target: [0, 20, 0] }); } catch (e) {}

let spin = 0;
async function put(mat, from, to, name = mat) {
    const cube = new Cube({ name, from, to, origin: [0, 0, 0] }).init();
    cube.applyTexture(tex, true);
    const [sx, sy] = swatch(mat);
    for (const f in cube.faces) cube.faces[f].uv = [sx, sy, sx + 8, sy + 8];
    Canvas.updateAll();
    if (!SILENT) try { preview.controls.rotateLeft(0.025); preview.controls.update(); } catch (e) {}
    spin++;
    await sleep(STEP_MS);
    return cube;
}

let seed = 3;
const rnd = () => ((seed = (seed * 16807) % 2147483647) / 2147483647);
const stones = ['stone', 'stone2', 'stone3', 'stone', 'moss'];
const pick = (y) => stones[Math.floor(rnd() * (y < 8 ? 5 : 4))]; // moss low down

// 1. Foundation
await put('mortar', [-10, 0, -10], [10, 1, 10], 'foundation');
// 2. Stone walls, course by course (brick bond: odd courses shift by half a block)
for (let course = 0; course < 6; course++) {
    const y0 = 1 + course * 4, y1 = y0 + 4, shift = course % 2 ? 2 : 0;
    for (let x = -8 + shift; x < 8; x += 4) {
        const a = Math.max(-8, x), b = Math.min(8, x + 4);
        await put(pick(y0), [a, y0, -8], [b, y1, -6], 'wall');
        await put(pick(y0), [a, y0, 6], [b, y1, 8], 'wall');
    }
    for (let z = -6 + shift; z < 6; z += 4) {
        const a = Math.max(-6, z), b = Math.min(6, z + 4);
        await put(pick(y0), [-8, y0, a], [-6, y1, b], 'wall');
        await put(pick(y0), [6, y0, a], [8, y1, b], 'wall');
    }
}
// 3. Door, arch and a torch
await put('darkwood', [-2.5, 1, 7.6], [2.5, 9, 8.4], 'door');
await put('stone3', [-3.5, 9, 7.8], [3.5, 10.5, 8.6], 'arch');
await put('gold', [3.6, 7, 8.2], [4.6, 9, 9.2], 'torch');
// 4. Windows
await put('glass', [-1.5, 15, -8.3], [1.5, 19, -7.7], 'window');
await put('glass', [-8.3, 15, -1.5], [-7.7, 19, 1.5], 'window');
await put('glass', [7.7, 15, -1.5], [8.3, 19, 1.5], 'window');
// 5. Wooden platform and crenellations
await put('wood', [-10, 25, -10], [10, 27, 10], 'platform');
for (let i = -10; i < 10; i += 4) {
    await put('stone3', [i, 27, -10], [i + 2, 30, -8], 'merlon');
    await put('stone3', [i, 27, 8], [i + 2, 30, 10], 'merlon');
}
for (let i = -6; i < 8; i += 4) {
    await put('stone3', [-10, 27, i], [-8, 30, i + 2], 'merlon');
    await put('stone3', [8, 27, i], [10, 30, i + 2], 'merlon');
}
// 6. Roof posts and a stepped roof
for (const [x, z] of [[-7, -7], [6, -7], [-7, 6], [6, 6]]) await put('darkwood', [x, 27, z], [x + 1, 36, z + 1], 'post');
const tiers = [[24, 'roof'], [19, 'roof2'], [14, 'roof'], [9, 'roof2'], [5, 'roof'], [2, 'roof2']];
tiers.forEach(() => {});
for (const [i, [w, m]] of tiers.entries()) {
    const h = w / 2, y = 36 + i * 2;
    await put(m, [-h, y, -h], [h, y + 2, h], 'roof');
}
// 7. Banner on a pole
await put('darkwood', [-0.4, 48, -0.4], [0.4, 58, 0.4], 'pole');
await put('banner', [0.4, 53, -0.15], [6, 57.5, 0.15], 'banner');
await put('gold', [-0.7, 58, -0.7], [0.7, 59.4, 0.7], 'finial');

// Final: a slow lap around it
for (let i = 0; i < (SILENT ? 0 : 90); i++) {
    try { preview.controls.rotateLeft(0.035); preview.controls.update(); } catch (e) {}
    await sleep(33);
}
Codecs.project.write(Codecs.project.compile(), 'C:/softdev/DANgine/tools/blockbench/models/watchtower.bbmodel');
const result = { cubes: Outliner.elements.length, saved: 'tools/blockbench/models/watchtower.bbmodel' };
if (SILENT) { Project.saved = true; await Project.close(true); } // no tabs piling up in the hidden window
return result;
