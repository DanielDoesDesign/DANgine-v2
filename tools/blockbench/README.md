# Blockbench for DANgine

The project's own Blockbench, kept in this folder and driven over MCP.

- `setup.ps1`: installs the latest official Blockbench (native ARM64 here) into `app/` and fetches the
  [Blockbench MCP plugin](https://github.com/jasonjgardner/blockbench-mcp-plugin) into `plugins/mcp.js`.
  Re-run to update.
- `launch.ps1`: starts it with its own settings in `userdata/`, so other Blockbench installs aren't touched.

## One-time step
In Blockbench: **File > Plugins > Load Plugin from File** and pick `tools/blockbench/plugins/mcp.js`.
It stays installed (in `userdata/`). The plugin then serves MCP at `http://localhost:3000/bb-mcp`,
which `.mcp.json` lists as `blockbench`. Claude Code needs a session reload to pick that up.

The plugin can run code inside Blockbench: it listens on localhost only.

## Models for the game
Model at 16 px per block (1 block = 1 m). Export with **File > Export > Export OBJ Model** into
`game/sandbox/assets/models/`; the engine loads OBJ + MTL + PNG (see docs/milestones/M6.md).
