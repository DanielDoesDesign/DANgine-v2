# Blender level pipeline {#blender}

**Work in progress (M15).** Cave levels are modelled in Blender, exported as `.glb`, and opened in the level
editor. Tile and generated dungeons stay as they are; this is a second way to make a level. Blockbench is still
the tool for entities and props.

## Status

| Step | What | Status |
|---|---|---|
| B0 | `tools/Blender/blender.cmd` (opens Blender, or passes arguments for headless runs) | done (points at 5.0 until B1) |
| B1 | Blender 5.x ARM64, at least 5.1 (needed by the official MCP) | planned |
| B2 | Blender Lab's official MCP server, registered in `.mcp.json` as `blender` | planned |
| B3 | The DANgine Blender extension: New cave, Validate, Export to DANgine, headless export, test fixture | planned |
| C1 | Engine glTF loader on `cgltf` (`dangine/gltf_model.h`) | planned |
| C2 | Cave collision through Jolt triangle meshes (ENGINE_SPLIT.md P1) | planned |
| C3 | Scene levels: a World built from a `.glb` (areas, portals, lighting, hot reload) | planned |
| C4 | The editor opens, reimports and places entities in scene levels | planned |
| C5 | Cave navigation (Recast/Detour navmesh) for brains and `player_goto` | planned |
| C6 | The first real cave, built over the Blender MCP | planned |

## Who owns what

- **Blender** owns the geometry, how it is cut into areas, the portals between areas and the collision
  proxies. The `.blend` file is the source of truth.
- **The level editor** owns everything placed: entities, lights, spawns, fog. The level JSON stays the editor's
  document and references the exported `.glb`:
  `{"scene": "levels/<name>.glb", "entities": [...], "fog": {...}}`.

## Files

| What | Where |
|---|---|
| Source scenes | `game/sandbox/assets_src/levels/<name>.blend` (not copied next to the game) |
| Exports | `game/sandbox/assets/levels/<name>.glb` and `<name>.export.json` (QC report, counts, time) |
| Level documents | `game/sandbox/assets/maps/<name>.json` (as today) |
| Tools | `tools/Blender/blender.cmd`, `tools/Blender/dangine_blender/` (extension), `export_level.py`, `make_fixture.py` |
| Test fixture | `tests/data/` (a small `.glb` built by `make_fixture.py`, so tests need no `.blend`) |

## The contract

**Units and axes.** Metres. Blender's +Z up is exported as glTF +Y up, which is the engine's convention. Yaw 0
looks along -Z.

**Areas.** Each top-level collection `AREA_<id>` is one area (`<id>` uses `[a-z0-9_]`). Export turns each
collection into a parent node holding its meshes. Custom properties starting with `dg_` (for example
`dg_ambient`) go out as glTF extras on that node.

**Portals.** A mesh named `PORTAL_<a>__<b>` (two underscores) holds one planar, convex polygon: the opening
between areas `a` and `b`. Portals drive culling and streaming, exactly as in grid dungeons (STREAMING.md
stage 3).

**Collision.** Meshes named `<name>_col` are collision only and are not drawn. An area with no `_col` meshes
collides with its render meshes. A render mesh with the custom property `dg_nocollide` is left out of
collision.

**Materials.** Principled BSDF with a base-colour image texture, drawn with nearest filtering for the pixel-art
look. Vertex colours multiply the texture.

## Quality gate

Validate runs before every export, in the panel and headless. An error blocks the export. A warning is listed
in the report and in the editor's status bar.

| Errors | Warnings |
|---|---|
| unapplied scale or rotation on a mesh | non-manifold render mesh |
| an object in no `AREA_` collection | inconsistent normals |
| a `_col` mesh that is not manifold | n-gons (triangulated on export) |
| a portal that is not planar or not convex, or does not touch exactly two areas | `.001`-style duplicate names (renamed deterministically) |
| a missing texture | an area over its triangle budget |
| two areas with the same id | |

## Commands

Open Blender: `tools\Blender\blender.cmd`

Headless export (non-zero exit code on any QC error):

    tools\Blender\blender.cmd -b game\sandbox\assets_src\levels\<name>.blend --python-exit-code 1 ^
        --python tools\Blender\export_level.py -- --out game\sandbox\assets\levels\<name>.glb

Add `--check-only` to validate without writing anything.

## Later

- A cooked binary format for shipping, added only if measured load times call for it.
- Generated detail on cave meshes.
- A live Blender-to-editor sync add-on (watching the `.glb` for changes covers most of what it would do).
