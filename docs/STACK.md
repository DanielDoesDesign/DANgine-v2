# Tech stack

What DANgine is built with, and what each piece does for us. New libraries are added only after the
user approves them (see CLAUDE.md).

## Language and build

| | Used for |
|---|---|
| **C++20** | the engine, the editor and the game |
| **Clang / LLVM** (Clang 20, Windows ARM64) | the only compiler |
| **CMake** with presets (`debug`, `release`) | the build; `cmake --build --preset debug` |
| **vcpkg** (manifest `vcpkg.json`, custom triplets in `triplets/`) | every third-party library |
| **clang-format** (`.clang-format`) | formatting |

## Libraries (vcpkg)

| Library | Used for |
|---|---|
| **SDL3** | window, input, gamepads, timing, file paths: the platform layer |
| **OpenGL 4.6** via **glad** | the only render backend (on this ARM64 machine it runs through Microsoft's D3D12 layer) |
| **GLSL** | shaders, in `engine/shaders/` |
| **Dear ImGui** (docking branch) | the engine menu (F12), console, debug overlay, and the whole editor UI |
| **ImPlot** | plots in ImGui: the studio's Effects tab (curves over a particle's life); linked by `dangine_particles_editor` only, never by a shipping game |
| **GLM** | maths, with the same types as GLSL |
| **stb** (`stb_image`, `stb_image_write`) | loading textures, writing PNG captures |
| **nlohmann-json** | levels, settings, scenarios, quests, cutscenes and the MCP protocol |
| **cpp-httplib** | the MCP server's HTTP transport |
| **Blend2D** | anti-aliased 2D vector drawing for the editor's ortho views (editor library only) |
| **cgltf** | reading glTF (`.glb`): the Blender cave levels (`gltf_model.h`) |
| **Jolt Physics** | the collision world: static solids and terrain, casts, raycasts, overlaps, and the player and monsters as `CharacterVirtual` capsules (`collision.h`); built with clang-cl (`triplets/`) |
| **RmlUi** (with FreeType) | the game's UI standard: panels as RML / RCSS documents with a C++ mediator each (`dangine_ui`, `docs/engine/ui.md`) |
| **miniaudio** (header-only) | sound: the audio service's real backend (device, mixing, 3D, decoding WAV / MP3 / FLAC, streaming); the opt-in module `dangine_miniaudio` (`docs/engine/audio.md`) |
| **spdlog** | the log's stdout (colour) and rotating file outputs; levels, categories and the other outputs are the engine's own (`docs/engine/log.md`) |
| **doctest** | unit tests (`tests/test_*.cpp`) |

Planned for M15 steps 15–21, already approved: **recastnavigation**
(cave navmesh), and **uv** (runs the official Blender MCP).

## Content tools

| Tool | Used for |
|---|---|
| **Blockbench** (`tools/blockbench/`) | props, characters, rigs and animation clips |
| **Blender** (`tools/Blender/`) | cave levels (M15, planned) |
| **Doxygen** (+ Graphviz, optional) | the generated docs: `cmake --build --preset debug --target docs` |

## Data

JSON and CSV, all plain files that diff well: levels, settings, quests, cutscenes, data tables.

## Workflow

Claude Code works from `CLAUDE.md` and `docs/`, and drives the running engine over its MCP server
(`docs/DEVTOOLS.md`). Git and GitHub for version control.
