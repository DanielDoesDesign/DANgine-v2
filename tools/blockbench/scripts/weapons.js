// Builds the weapon models live in Blockbench (run with: node tools/blockbench/bb.mjs -f this file).
// Each weapon is a few cubes (16 units = 1 m in the game), grip at the origin, pointing up +Y,
// textured from a small pixel-art palette (8x8 swatches with dither and a bevel). Saves the
// .bbmodel (editable) and exports OBJ + MTL + PNG for the engine.
const OUT = 'C:/softdev/DANgine/game/sandbox/assets/models/weapons';
// Hidden window (launch.ps1 -Hidden): no animation, build at full speed.
const SILENT = globalThis.BB_SILENT === true || document.hidden;
const STEP_MS = SILENT ? 0 : 120;
const sleep = (ms) => (ms > 0 ? new Promise((r) => setTimeout(r, ms)) : Promise.resolve());

// Palette: swatch index -> [r, g, b] base. 4 x 4 swatches of 8 px in a 32 px texture.
const MATERIALS = {
    steel: [150, 156, 166], edge: [206, 212, 220], iron: [86, 88, 96], brass: [184, 144, 60],
    leather: [92, 58, 36], wood: [128, 88, 50], darkwood: [78, 52, 30], string: [222, 214, 190],
    feather: [176, 52, 44], featherwhite: [226, 222, 214], gem: [168, 40, 56], gold: [222, 182, 72],
};
const NAMES = Object.keys(MATERIALS);

function paletteDataURL() {
    const c = document.createElement('canvas');
    c.width = c.height = 32;
    const g = c.getContext('2d');
    let seed = 7;
    const rnd = () => ((seed = (seed * 1103515245 + 12345) & 0x7fffffff) / 0x7fffffff);
    NAMES.forEach((name, i) => {
        const [r, gr, b] = MATERIALS[name];
        const sx = (i % 4) * 8, sy = Math.floor(i / 4) * 8;
        for (let y = 0; y < 8; y++) {
            for (let x = 0; x < 8; x++) {
                let k = 1 + (rnd() - 0.5) * 0.16;               // dither
                if (x === 0 || y === 0) k *= 1.18;               // bevel light
                if (x === 7 || y === 7) k *= 0.78;               // bevel shade
                const f = (v) => Math.max(0, Math.min(255, Math.round(v * k)));
                g.fillStyle = `rgb(${f(r)},${f(gr)},${f(b)})`;
                g.fillRect(sx + x, sy + y, 1, 1);
            }
        }
    });
    return c.toDataURL('image/png');
}
const swatch = (name) => { const i = NAMES.indexOf(name); return [(i % 4) * 8, Math.floor(i / 4) * 8]; };

// [material, from, to]
const WEAPONS = {
    sword: [
        ['brass', [-1, -1, -1], [1, 0, 1]],          // pommel
        ['leather', [-0.75, 0, -0.75], [0.75, 4, 0.75]], // grip
        ['brass', [-3, 4, -1], [3, 5, 1]],           // cross-guard
        ['steel', [-1, 5, -0.5], [1, 15, 0.5]],      // blade
        ['iron', [-0.25, 5, -0.6], [0.25, 13, 0.6]], // fuller
        ['edge', [-0.6, 15, -0.4], [0.6, 16.5, 0.4]], // tip
    ],
    dagger: [
        ['iron', [-0.75, -0.75, -0.75], [0.75, 0, 0.75]],
        ['leather', [-0.6, 0, -0.6], [0.6, 3, 0.6]],
        ['iron', [-2, 3, -0.75], [2, 3.75, 0.75]],
        ['steel', [-0.75, 3.75, -0.35], [0.75, 9, 0.35]],
        ['edge', [-0.4, 9, -0.25], [0.4, 10.25, 0.25]],
    ],
    axe: [
        ['wood', [-0.6, 0, -0.6], [0.6, 15, 0.6]],      // haft
        ['iron', [-0.8, 15, -0.8], [0.8, 15.6, 0.8]],    // cap
        ['iron', [0.6, 11, -0.7], [3, 14, 0.7]],         // cheek
        ['steel', [3, 10, -0.5], [4.4, 15, 0.5]],        // blade
        ['edge', [4.4, 10.5, -0.3], [5, 14.5, 0.3]],     // edge
        ['iron', [-2.2, 12, -0.5], [-0.6, 13, 0.5]],     // back spike
        ['leather', [-0.7, 1, -0.7], [0.7, 3.5, 0.7]],   // wrap
    ],
    hammer: [
        ['darkwood', [-0.6, 0, -0.6], [0.6, 13, 0.6]],
        ['leather', [-0.7, 0.5, -0.7], [0.7, 4, 0.7]],
        ['iron', [-3.5, 12, -1.75], [3.5, 15.5, 1.75]],  // head
        ['steel', [-3.7, 12.3, -1.9], [-2.7, 15.2, 1.9]], // faces
        ['steel', [2.7, 12.3, -1.9], [3.7, 15.2, 1.9]],
        ['brass', [-0.9, 11.4, -0.9], [0.9, 12, 0.9]],   // collar
    ],
    bow: [
        ['leather', [-0.6, -2, -0.6], [0.6, 2, 0.6]],    // grip
        ['wood', [-0.5, 2, -0.45], [0.5, 6, 0.45]],      // upper limb, curving back
        ['wood', [-1.4, 6, -0.4], [-0.4, 9, 0.4]],
        ['wood', [-2.3, 9, -0.35], [-1.3, 11, 0.35]],
        ['darkwood', [-2.8, 11, -0.3], [-1.9, 11.8, 0.3]],
        ['wood', [-0.5, -6, -0.45], [0.5, -2, 0.45]],    // lower limb
        ['wood', [-1.4, -9, -0.4], [-0.4, -6, 0.4]],
        ['wood', [-2.3, -11, -0.35], [-1.3, -9, 0.35]],
        ['darkwood', [-2.8, -11.8, -0.3], [-1.9, -11, 0.3]],
        ['string', [-2.55, -11.4, -0.08], [-2.4, 11.4, 0.08]], // string
    ],
    arrow: [
        ['wood', [-0.25, 0, -0.25], [0.25, 12, 0.25]],
        ['steel', [-0.6, 12, -0.15], [0.6, 13, 0.15]],
        ['edge', [-0.3, 13, -0.1], [0.3, 14, 0.1]],
        ['feather', [-0.9, 0.5, -0.05], [0.9, 3, 0.05]],
        ['featherwhite', [-0.05, 0.5, -0.9], [0.05, 3, 0.9]],
    ],
};

async function build(name, parts) {
    newProject(Formats.free);
    Project.name = name;
    Project.texture_width = Project.texture_height = 32;
    const tex = new Texture({ name: `${name}.png` }).fromDataURL(paletteDataURL()).add(false);
    await sleep(300);
    const cubes = [];
    for (const [i, [mat, from, to]] of parts.entries()) {
        const cube = new Cube({ name: `${name}_${i}_${mat}`, from, to, origin: [0, 0, 0] }).init();
        cube.applyTexture(tex, true);
        const [sx, sy] = swatch(mat);
        for (const f in cube.faces) cube.faces[f].uv = [sx, sy, sx + 8, sy + 8];
        cubes.push(cube);
        Canvas.updateAll();
        await sleep(STEP_MS);
    }
    selected.length = 0;
    cubes.forEach((c) => c.select(true));
    try { BarItems.focus_on_selection?.trigger({}); } catch (e) {}
    Canvas.updateAll();
    await sleep(600);
    Codecs.project.write(Codecs.project.compile(), `${OUT}/${name}.bbmodel`);
    Codecs.obj.write(null, `${OUT}/${name}.obj`);
    return { name, cubes: cubes.length };
}

const only = typeof WEAPON_ONLY === 'string' ? [WEAPON_ONLY] : Object.keys(WEAPONS);
const done = [];
for (const name of only) {
    done.push(await build(name, WEAPONS[name]));
    await sleep(900);
}
return done;
