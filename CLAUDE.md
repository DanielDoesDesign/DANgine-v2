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
- `docs/diagrams/`: Mermaid diagrams (UML class, flow, state) of how parts fit, starting with agents; how I explain structure to the user (view: `Ctrl+Shift+V` in VS Code with `bierner.markdown-mermaid`).
  - `source_agent.md`: **read before any agent feature.** The source game's agent (shell, slots, agent types, archetypes, creation, intent, signals) with the user's notes on how to read it, and in section 8 the port now against the source; keep both up to date.
- `docs/HISTORY.md`: what each milestone built, how it was proven, and the decisions that still hold.
- `docs/design/`: plans still being built, each with a status per step:
  - `SQUADFARE.md`: the port of the Godot game Squadfare (`game/squadfare/`, branch `port`); decisions in `port/DECISIONS.md`.
  - `SCENE_GRAPH.md`: parented entities and cameras as entities (before the port resumes); it also holds the paused cameras plan.
  - `ENGINE_SPLIT.md`: M15, the editor and every generic system move into the engine; then Jolt physics (done to step 18; 19–21 abandoned for now).
  - `BLENDER.md`: M15, the Blender cave-level pipeline.
  - `STREAMING.md`: linked portals between worlds, and authoring.
  - `BRAIN_EDITOR.md`: the studio's Brain tab, where agent brains are watched and edited (the decision tree with the path taken, what the bot knew, a timeline of thinks; GOAP plans later); Quick Edit tracks one agent in a read-only quick view.
  - `AI.md`: backlog: GOAP decision making for allies, NPCs and enemies; recruiting companions.
  - `SCENE_STACK.md`: the menu as its own scene (like DANgine v1's state stack), levels behind a loading screen; before the UI plan.
  - `UI.md`: the game's panels on swappable UI libraries (a mediator per open panel, backends picked per scene, themes); why the current buttons miss clicks.
  - `UI_INPUT.md` (later): who gets the mouse when panels sit over play: input modes per panel (modal, blocking, passthrough), RmlUi's `pointer-events`, the UI processed before the game update, input consumption.
  - `RENDER_PIPELINE.md`: the frame as four groups: A sub-viewports and B the viewport (the game, open to new stages), C debug and D editor (each its own target, locked); steps to typed stage handles and guardrails.
  - `SCENE_TREE.md`: RmlUi as the game UI standard (a folder per panel), studio workspaces (saved layouts, the UI viewer), the editor's scene tree (layers and entities, visibility, inspector; panel owners highlighted).
  - `STUDIO.md`: the studio's tabs (Level, Tables, UI) as workspaces, opt-in C++ reflection for a Unity-like component inspector, tweaks (every edit a tweak until baked; ignored in release).
  - `SPRITE_PIPELINE.md`: characters as sprites rendered from one template `.blend` (the player rig); the player first, then normal maps for lighting and indexed team-colour bands; originals kept in `tools/player_sprites/reference/`.
  - `ECONOMY.md`: Squadfare's RTS-style team economy: personal coins, team gems from extractors at gem deposits, power as a level (generators vs use, low power stops buildings), a build menu; game side.
  - `AUDIO.md`: the audio service, its studio tools and its miniaudio backend (engine core, the default), sound events, emitters and music players (Squadfare's in `sounds.csv`).
  - `INPUT.md`: bindings (engine keys in F2 > Settings, game and editor controls in the studio's Settings), controllers (SDL3 gamepad, input mode), input actions as commands queued into agent intents; players possessing agents, teams and CPU players later.
  - `LEVEL_START.md` (done): a level loads with nobody possessed (the engine stopped making the player); a background camera before and after the game; game modes spawn and possess agents, as the source.
  - `AGENTS_TAB.md`: the studio's Agents tab shows an agent's composition: a real agent built by the game's factory on the bench, each component's shapes (colliders, hurtbox, pick box, gun mount, reach) drawn by a registry in the engine, a tree of its components and fields.
  - `AGENT_KIT.md` (shelved): the player and the Advanced AI bots as one agent kit, as the source's `agent.tscn` (only the wiring differs); guns and aim driven by each agent's intent, not by `scene.playerEntity`; stick commands and a scripted pad.

## The engine / game line

- Systems go into the engine, not the game. The editor is part of the engine. The game runs on top of the engine.
- **Always ask me** which side a new feature or technology belongs on (engine, editor or game) before building it, even when it seems obvious. The line got blurred once while features piled up, and that cost a full refactor (M15).
- The engine provides the mechanism and the game registers the meaning through hooks (`docs/engine/scene.md`). The engine never includes a game header; the build checks this.
- **Quick Edit and the studio must not drift.** They are different interfaces and concepts, but every editor feature belongs in both. When you add a feature (menu item, panel, setting, toggle) to one, **ask me** how it should be implemented in the other before building that side (`docs/editor/editor.md`). Big edits (level files and metadata, bindings, data tables) are the exception: studio-only modals in its existing menus, with no Quick Edit side and no asking.

## The render pipeline

- The game draws only into **A** (adjustable low-res view) and **B** (the hud and more consistent resolution of the game). Debug draws into **C**, the editor into **D**, each its own target over B (`docs/design/RENDER_PIPELINE.md`).
- A and B stages may be added through the API. **Always ask me before** adding a stage to C or D, adding a new drawing path, or drawing anything over the picture with ImGui (its background or foreground lists). Nothing that belongs to the picture is drawn by ImGui at `sceneRect`.
- The code guards it too: a broken rule is a `guard` assert (an error in the log; debug builds stop). Guards 1–2 are in `render/stages.cpp`, 3–4 in `engine/src/render/pipeline_guards.h`, the closed C and D lists in `dangine/render/dev_stages.h`. Never silence a guard, or grow `dev_stages.h`, to make something fit: fix the cause or ask me. The guards' checks are the regression suite (`ctest --preset regression`, release build), run now and then, not while developing.

## Stack at a glance

C++20, Clang, CMake + vcpkg, SDL3, OpenGL 4.6 / GLSL, Dear ImGui, GLM, doctest. Details: `docs/STACK.md`.

## Working rules

- Before writing code for a non-trivial task, propose a short plan and wait for my approval.
- Ask before adding a new library, package or tool, and say why it is needed.
- Do not commit, push or publish unless I ask.
- Use library helpers before making anything custom: the engine's math helpers (`dangine/math.h`) and drawing helpers (`dangine/draw.h`: lines, shapes, text), then GLM and the other libraries in `docs/STACK.md`. A missing helper goes into the library, not into one file.
- **Always name functions with a clear description of what they do:** a plain verb and the thing it acts on, understood without opening the body. No metaphors or cute names. From the agent visuals:

  | Never | Instead | What it does |
  |---|---|---|
  | `wear` | `applyVisualMode` | adds and removes components to match the agent's `VisualConfig` |
  | `dress` | `loadSingleSprite` | loads one sheet onto the agent |
  | `dressParts` | `loadLayeredSprites` | loads the legs and torso sheets |
  | `undressParts` | `removeTorsoEntity` | destroys the torso child entity |

- Two modes, switched on my command:
  - **Present** (the default while I'm chatting): build it, make sure it compiles, then hand it to me with a short list of what to try. No MCP check runs or new tests unless I ask. It's fine if something breaks; I'll report it.
  - **Away** (I say I'm stepping away): verify over MCP as much as needed.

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
