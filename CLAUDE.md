# DANgine 

simple graphics, but craftly made. Old school vibes.

## Start here

- `docs/BRIEF.md` — what this project is, its premise, theme, goals and constraints.
- `docs/STACK.md` — the chosen technologies and why.
- `docs/KICKOFF.md` — the first planning task to do.
- `docs/DEVTOOLS.md` — how to drive and test the running engine over MCP (tools, scenarios).
- `docs/COMMANDS.md` — keys, console commands and cvars (generated: `doc_commands docs/COMMANDS.md`).
- `docs/milestones/` — what each milestone built and how it was verified.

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

