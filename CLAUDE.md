# DANgine 

simple graphics, but craftly made. Old school vibes.

## Start here

- `docs/ARCHITECTURE.md` — the architecture; browse it as generated docs with `cmake --build --preset debug --target docs` (build/debug/docs/html/index.html).
- `docs/BRIEF.md` — what this project is, its premise, theme, goals and constraints.
- `docs/STACK.md` — the chosen technologies and why.
- `docs/KICKOFF.md` — the first planning task to do.
- `docs/DEVTOOLS.md` — how to drive and test the running engine over MCP (tools, scenarios).
- `docs/COMMANDS.md` — keys, console commands and cvars (generated: `doc_commands docs/COMMANDS.md`).
- `docs/milestones/` — what each milestone built and how it was verified.
- `docs/design/STREAMING.md` — work-in-progress plan: overworld chunks, dungeon areas/portals, linked portals (status per stage).
- `docs/design/AI.md` — backlog: GOAP decision making for allies, NPCs and enemies; recruiting companions.
- `docs/design/ENGINE_SPLIT.md` — work in progress (M15): moving the editor and every generic system from the game into the engine; physics on Jolt (status per step).
- `docs/design/BLENDER.md` — work in progress (M15): the Blender cave-level pipeline: who owns what, the export contract and QC gate, commands (status per step).

## Stack at a glance

- **Programming language:** C++
- **Compiler & toolchain:** Clang / LLVM
- **Build system & packages:** CMake, vcpkg
- **Game engine / framework:** SDL3
- **Graphics API:** OpenGL 4.6
- **Shader language:** GLSL
- **Engine building blocks:** SDL3 (platform layer), Dear ImGui, GLM, stb libraries, Tracy Profiler, RenderDoc
- **Data & storage:** JSON / plain files
- **AI-assisted dev workflow (Claude Code):** CLAUDE.md + docs/
- **Testing & code quality:** Catch2 / doctest / GoogleTest, Formatters & linters
- **Version control, CI & distribution:** Git + GitHub

## Working rules

- Before writing code for a non-trivial task, propose a short plan and wait for my approval.
- Ask before adding a new library, package or tool, and say why it is needed.
- Do not commit, push or publish unless I ask.

No sub agents that burn tokens.  Rules will get added as we go.  Create an MCP server EARLY so that you can do iterative development and see feedback without taking screenshots all the time.


## Subagents and the MCP server

Every running engine opens its own MCP server, so parallel agents must never share one.

- **The assigning agent hands out the resources.** Each subagent gets its own worktree (`C:/softdev/DANgine-<name>`, branch `<branch>-<name>`), its own MCP port (7790 belongs to the main session; give subagents 7791 and up, never reused while another agent is running), and its own build folder (its worktree's `build/`). Put these in the subagent's prompt.
- **The subagent creates its own instance.** It builds in its worktree and launches its own engine with `--hidden +mcp_port <its port>`. It only talks to that port: never the user's game, the main session's engine, or another agent's.
- **No shared scripts or files.** A subagent writes helper scripts (curl wrappers and so on) under its own name or worktree, and never edits a script another agent uses.
- **Kill only your own process,** by the PID you launched, or by a command line that contains your own `+mcp_port <port>`. Never kill by image name.
