# Tech stack — DANgine 

Chosen in SoftSetup. Treat these as decisions unless they conflict with the brief — if so, raise it before coding.

## Programming language

- **C++** — Fast, close to the hardware: the language of AAA engines and Unreal.

## Compiler & toolchain

- **Clang / LLVM** — Modern cross-platform C/C++ compiler with excellent error messages.

## Build system & packages

- **CMake** — The de-facto standard C/C++ build generator.
- **vcpkg** — Microsoft's C/C++ package manager, integrates with CMake.

## Game engine / framework

- **SDL3** — Battle-tested cross-platform layer for windows, input, audio, GPU.

## Graphics API

- **OpenGL 4.6** — The classic cross-platform API: the easiest way to learn GPU programming.

## Shader language

- **GLSL** — OpenGL/Vulkan shading language.

## Engine building blocks

- **SDL3 (platform layer)** — Window, input, audio, file I/O, gamepads.
- **Dear ImGui** — Editor and debug UI.
- **GLM** — Header-only maths library matching GLSL types.
- **stb libraries** — Single-file image, font and more loaders.
- **Tracy Profiler** — Real-time frame profiler.
- **RenderDoc** — Frame debugger for graphics.

## Data & storage

- **JSON / plain files** — Save data as human-readable files.

## AI-assisted dev workflow (Claude Code)

- **CLAUDE.md + docs/** — Project memory Claude reads every session.

## Testing & code quality

- **Catch2 / doctest / GoogleTest** — C++ unit testing.
- **Formatters & linters** — Prettier/ESLint, Ruff, clang-format, rustfmt.

## Version control, CI & distribution

- **Git + GitHub** — Version control and hosting.

