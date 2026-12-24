# Blockbench for DANgine

The project's own Blockbench, kept in this folder and driven over MCP.

- `setup.ps1`: installs the latest official Blockbench (native ARM64 here) into `app/` and fetches the
  [Blockbench MCP plugin](https://github.com/jasonjgardner/blockbench-mcp-plugin) into `plugins/mcp.js`.
  Re-run to update.
- `launch.ps1`: starts it with its own settings in `userdata/`, so other Blockbench installs aren't touched.

## Silent (background) use
- `launch.ps1 -Hidden`: starts Blockbench and hides its window as soon as it appears; it keeps running
  in the background with DevTools on `127.0.0.1:9229` and MCP on `localhost:3000/bb-mcp`.
- `window.ps1 -Show` / `-Hide`: bring the window back to watch, or hide it again.
- `node bb.mjs -f scripts/<build>.js`: runs a build inside Blockbench. With the window hidden, builds
  skip the animation and camera spin (a few seconds), save their `.bbmodel` to `models/`, and close
  their tab. With the window shown they build cube by cube so you can watch.
- `node mcp.mjs list` / `node mcp.mjs call <tool> '<json>'`: the plugin's MCP tools from a script.

## One-time step
In Blockbench: **File > Plugins > Load Plugin from File** and pick `tools/blockbench/plugins/mcp.js`
(or, with the DevTools port open: `node bb.mjs "const p = new Plugin(); await p.loadFromFile({path: '<repo>/tools/blockbench/plugins/mcp.js'}, true); return p.installed"`).
It stays installed (in `userdata/`). The plugin then serves MCP at `http://localhost:3000/bb-mcp`,
which `.mcp.json` lists as `blockbench`. Claude Code needs a session reload to pick that up.

The plugin can run code inside Blockbench: it listens on localhost only.

## Models for the game
Model at 16 px per block (1 block = 1 m). Export with **File > Export > Export OBJ Model** into
`game/sandbox/assets/models/`; the engine loads OBJ + MTL + PNG (see docs/milestones/M6.md).

## The prop set (`scripts/assets.js`)

34 models in one style: the 3D replacements for the old billboards (tree, dead tree, rock,
reeds, grave, pillar, barrel, chest, gem, potion, quiver), world pieces (crate, fence, cart,
lamppost, signpost, campfire, bench, table, anvil, hay bale, bush, mushroom, log pile, cauldron,
bookshelf, banner, bucket) and the weapons (dagger, sword, axe, hammer, bow, arrow: pickups,
the held view-model and arrows in flight; grip at the origin, blades up +y), and the dungeon
gate pieces (gateway, wall panel, panel button, danger lamp; backs at z = 0 against the wall).

- Cubes only, 16 units = 1 m, whole-unit sizes. Each face gets its own patch of the atlas at
  1 texel per unit, so nothing stretches (`tests/test_bb_models.cpp` checks every face edge).
- All colours come from one palette, painted by shared material painters (planks, bark,
  leaves, stone, metal, cloth...). Front = +z.
- Rebuild (Blockbench running with `launch.ps1 -Hidden`; about 4 s):
  `node tools/blockbench/bb.mjs -f tools/blockbench/scripts/assets.js`. To rebuild only some,
  first run `node tools/blockbench/bb.mjs "globalThis.BB_ONLY=['tree']"`.
- Output goes to `game/sandbox/assets/models/bb/<name>.obj/.mtl/.png` (the prefabs load these),
  plus editable `.bbmodel` files in `tools/blockbench/models/`.
- In game: `level gallery models` puts you in the model hall, where they all stand in a grid.
