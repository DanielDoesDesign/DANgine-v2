# DANgine 

simple graphics, but craftly made. Old school vibes.

## Start here

- `docs/ARCHITECTURE.md`: the architecture (engine, editor, game). Browse it as generated docs with `cmake --build --preset debug --target docs` (build/debug/docs/html/index.html).
- `docs/BRIEF.md`: what this project is, its theme and tone.
- `docs/STACK.md`: the libraries and tools we use, and what each is for.
- `docs/GAME_LAYOUT.md`: the standard game folder (`game/<name>/`) and opt-in engine modules (`engine/modules/`).
- `docs/engine/`, `docs/editor/`, `docs/squadfare/`, `docs/sandbox/` (parked): one guide per part, grouped by build target.
- `docs/DEVTOOLS.md`: how to drive and test the running engine over MCP (tools, scenarios).
- `docs/COMMANDS.md`: keys, console commands and cvars (generated: `doc_commands docs/COMMANDS.md`).
- `docs/PERF_NOTES.md`: fps drops and slow spots seen during MCP checks, noted and left for the user to prompt.
- `docs/HISTORY.md`: what each milestone built, how it was proven, and the decisions that still hold.
- `docs/design/`: plans still being built, each with a status per step:
  - `SQUADFARE.md`: the port of the Godot game Squadfare (`game/squadfare/`, branch `port`); decisions in `port/DECISIONS.md`.
  - `SCENE_GRAPH.md`: parented entities and cameras as entities (before the port resumes); it also holds the paused cameras plan.
  - `ENGINE_SPLIT.md`: M15, the editor and every generic system move into the engine; then Jolt physics (done to step 18; 19–21 abandoned for now).
  - `BLENDER.md`: M15, the Blender cave-level pipeline.
  - `STREAMING.md`: linked portals between worlds, and authoring.
  - `AI.md`: backlog: GOAP decision making for allies, NPCs and enemies; recruiting companions.
  - `SCENE_STACK.md`: the menu as its own scene (like DANgine v1's state stack), levels behind a loading screen; before the UI plan.
  - `UI.md`: the game's panels on swappable UI libraries (a mediator per open panel, backends picked per scene, themes); why the current buttons miss clicks.
  - `UI_INPUT.md` (later): who gets the mouse when panels sit over play: input modes per panel (modal, blocking, passthrough), RmlUi's `pointer-events`, the UI processed before the game update, input consumption.
  - `SCENE_TREE.md`: RmlUi as the game UI standard (a folder per panel), studio workspaces (saved layouts, the UI viewer), the editor's scene tree (layers and entities, visibility, inspector; panel owners highlighted).
  - `STUDIO.md`: the studio's tabs (Level, Tables, UI) as workspaces, opt-in C++ reflection for a Unity-like component inspector, tweaks (every edit a tweak until baked; ignored in release).
  - `SPRITE_PIPELINE.md`: characters as sprites rendered from one template `.blend` (the player rig); the player first, then normal maps for lighting and indexed team-colour bands; originals kept in `tools/player_sprites/reference/`.
  - `AUDIO.md`: the audio service, its studio tools and its miniaudio backend (engine core, the default), sound events, emitters and music players (Squadfare's in `sounds.csv`).
  - `INPUT.md`: bindings (engine keys in F12 > Settings, game and editor controls in the studio's Settings), controllers (SDL3 gamepad, input mode), input actions as commands queued into agent intents; players possessing agents, teams and CPU players later.

## The engine / game line

- Systems go into the engine, not the game. The editor is part of the engine. The game runs on top of the engine.
- **Always ask me** which side a new feature or technology belongs on (engine, editor or game) before building it, even when it seems obvious. The line got blurred once while features piled up, and that cost a full refactor (M15).
- The engine provides the mechanism and the game registers the meaning through hooks (`docs/engine/scene.md`). The engine never includes a game header; the build checks this.
- **Quick Edit and the studio must not drift.** They are different interfaces and concepts, but every editor feature belongs in both. When you add a feature (menu item, panel, setting, toggle) to one, **ask me** how it should be implemented in the other before building that side (`docs/editor/editor.md`). Big edits (level files and metadata, bindings, data tables) are the exception: studio-only modals in its existing menus, with no Quick Edit side and no asking.

## Stack at a glance

C++20, Clang, CMake + vcpkg, SDL3, OpenGL 4.6 / GLSL, Dear ImGui, GLM, doctest. Details: `docs/STACK.md`.

## Working rules

- Before writing code for a non-trivial task, propose a short plan and wait for my approval.
- Ask before adding a new library, package or tool, and say why it is needed.
- Do not commit, push or publish unless I ask.
- Use library helpers before making anything custom: the engine's math helpers (`dangine/math.h`) and drawing helpers (`dangine/draw.h`: lines, shapes, text), then GLM and the other libraries in `docs/STACK.md`. A missing helper goes into the library, not into one file.

No sub agents that burn tokens.  Rules will get added as we go.  Verify work over the engine's MCP server (`docs/DEVTOOLS.md`) rather than with screenshots.


## File editing & Bash rules

- Always use the built-in Write or Edit tools rather than shell redirection.
- Never use `cat << EOF` with an unquoted delimiter to write code files.
- Always quote the heredoc delimiter (`cat << 'EOF'`) so bash treats all backslashes and `$` signs literally, or use the dedicated `Write` / `Edit` tools instead of bash heredocs.

## Subagents and the MCP server

Every running engine opens its own MCP server, so parallel agents must never share one.

- **The assigning agent hands out the resources.** Each subagent gets its own worktree (`C:/softdev/DANgine-<name>`, branch `<branch>-<name>`), its own MCP port (7790 belongs to the main session; give subagents 7791 and up, never reused while another agent is running), and its own build folder (its worktree's `build/`). Put these in the subagent's prompt.
- **The subagent creates its own instance.** It builds in its worktree and launches its own engine with `--hidden +mcp_port <its port>`. It only talks to that port: never the user's game, the main session's engine, or another agent's.
- **No shared scripts or files.** A subagent writes helper scripts (curl wrappers and so on) under its own name or worktree, and never edits a script another agent uses.
- **Kill only your own process,** by the PID you launched, or by a command line that contains your own `+mcp_port <port>`. Never kill by image name.
