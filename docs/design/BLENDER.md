# Blender level pipeline {#blender}

**Work in progress (M15).** Cave levels are modelled in Blender, exported as `.glb`, and opened in the level
editor. Tile and generated dungeons stay as they are; this is a second way to make a level. Blockbench is still
the tool for entities and props.

## Status

| Step | What | Status |
|---|---|---|
| B0 | `tools/Blender/blender.cmd` (opens Blender, or passes arguments for headless runs) | done |
| B1 | Blender 5.x ARM64, at least 5.1 (needed by the official MCP) | done: Blender 5.3.1 ARM64 (winget), `blender.cmd` points at it; the `blender.*` tests pass on it |
| B2 | Blender Lab's official MCP server, registered in `.mcp.json` as `blender` | planned |
| B3 | The DANgine Blender extension: New cave, Validate, Export to DANgine, headless export, test fixture | done: `dangine_blender` extension, shared `qc.py`/`export.py`, `export_level.py`, `make_fixture.py`, `blender.*` tests |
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

**Areas.** Each top-level collection `AREA_<id>` is one area (`<id>` uses `[a-z0-9_]`; a `.001` suffix is
ignored, so `AREA_hall.001` is a second `hall`). Export turns each collection into a parent node named
`AREA_<id>` holding its objects, with extras `{"dg_area": "<id>", ...}`: custom properties of the collection
starting with `dg_` (for example `dg_ambient`) are copied there. Objects keep their own custom properties as
node extras. Collections excluded from the view layer (unchecked in the outliner) are ignored: use them for
reference or scratch geometry. Cameras, lights, empties and other non-geometry objects outside areas are
ignored too (the level editor owns lights); inside an area, empties are exported as plain nodes.

**Portals.** A mesh named `PORTAL_<a>__<b>` (two underscores) holds one planar, convex polygon: the opening
between areas `a` and `b`. It lives in either area's collection and is exported under that area's node with
extras `{"dg_portal": ["a", "b"]}`. It touches an area when a corner or edge midpoint lies within 0.1 m
(scene property `dg_portal_tolerance`) of that area's geometry. Portals drive culling and streaming, exactly as in grid dungeons (STREAMING.md
stage 3).

**Collision.** Meshes named `<name>_col` are collision only and are not drawn; they are exported with extras
`{"dg_collision": true}` and the engine hides them. An area with no `_col` meshes collides with its render
meshes. A render mesh with the custom property `dg_nocollide` is left out of collision.

**Materials.** Principled BSDF with a base-colour image texture, drawn with nearest filtering for the pixel-art
look. Vertex colours multiply the texture.

## Quality gate

Validate runs before every export, in the panel and headless. An error blocks the export. A warning is listed
in the report and in the editor's status bar. Geometry checks use the evaluated meshes (modifiers applied, as
exported). Open edges that lie along a portal do not count as non-manifold: the cave continues in the next
area. Scale and rotation are checked in world space, so a scaled parent counts too.

| Errors | Warnings |
|---|---|
| unapplied scale or rotation on a mesh | non-manifold render mesh |
| an object in no `AREA_` collection | inconsistent normals |
| a `_col` mesh that is not manifold | n-gons (triangulated on export) |
| a portal that is not planar or not convex, or does not touch exactly two areas | `.001`-style duplicate names (renamed deterministically) |
| a missing texture | an area over its triangle budget |
| two areas with the same id | |
| an object in two areas, an invalid area id, an `AREA_` collection that is not top-level | |

## Commands

Open Blender: `tools\Blender\blender.cmd`

Headless export (non-zero exit code on any QC error):

    tools\Blender\blender.cmd -b game\sandbox\assets_src\levels\<name>.blend --python-exit-code 1 ^
        --python tools\Blender\export_level.py -- --out game\sandbox\assets\levels\<name>.glb

Add `--check-only` to validate without writing anything. Without `--out`, a `.blend` in
`assets_src/levels/` exports to `assets/levels/` (elsewhere: next to the `.blend`). The `.export.json` is
written on every export run, also when QC fails (`"ok": false`, no `.glb` written).

Rebuild the test fixture (`tests/data/cave_fixture.glb`, byte-identical on every run):

    tools\Blender\blender.cmd -b --factory-startup --python-exit-code 1 --python tools\Blender\make_fixture.py

`--fault unapplied_scale|dup_name|bent_portal|orphan` seeds one QC error (output goes to the temp folder).
Tests: `ctest --preset debug -L blender` (registered only when `blender.cmd` finds Blender).

## The Blender extension

`tools/Blender/dangine_blender/` is a Blender extension (Blender 5.0 or later). Install it once with
Edit > Preferences > Get Extensions > Install from Disk (zip the folder first, or build it with
`blender --command extension build --source-dir tools/Blender/dangine_blender`), or symlink the folder into a
local extension repository. The headless scripts use the folder directly and need no install.

The 3D View sidebar (N) has a **DANgine** tab:

- **New cave**: metric units, `AREA_start` and `AREA_hall` with placeholder rock, `PORTAL_start__hall`,
  `start_floor_col`, and a text block `DANgine rules` with these naming rules.
- **Export to**: the `.glb` path (blank uses the default above). The resolved path is shown under it.
- **Validate**: runs the quality gate; the result is listed in the panel and in the Info editor.
- **Export to DANgine**: validates, then writes the `.glb` and `.export.json`.

Export details: glTF binary, +Y up, modifiers applied, triangulated, textures embedded, only objects in
`AREA_` collections. `.001`-style names are renamed in the export only, in sorted order (`rock.001` ->
`rock_2`, `wall_col.001` -> `wall_2_col`). The area nodes and the `dg_*` extras are added by rewriting the
exported glTF JSON, so the `.blend` is never modified (the selection is restored after the export).

Custom properties the tools read:

| Property | On | Meaning |
|---|---|---|
| `dg_*` (any) | `AREA_` collection | copied to the area node's extras (for example `dg_ambient`) |
| `dg_tri_budget` | scene or `AREA_` collection | triangle budget per area (default 20000; the collection wins) |
| `dg_portal_tolerance` | scene | how close a portal must come to an area's geometry (default 0.1 m) |
| `dg_nocollide` | render mesh | left out of collision; also skips the non-manifold warning |

## Later

- A cooked binary format for shipping, added only if measured load times call for it.
- Generated detail on cave meshes.
- A live Blender-to-editor sync add-on (watching the `.glb` for changes covers most of what it would do).
