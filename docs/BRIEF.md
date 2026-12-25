# DANgine

> simple graphics, but craftly made. Old school vibes.

| | |
|---|---|
| **Status** | in development (milestone M15) |
| **Project type** | Game engine, with a game built on it |
| **Target platforms** | Windows |

## What it is

**DANgine** is a small engine for retro 3D games: the runtime (rendering, physics, levels, streaming,
scenes, dialogue, cutscenes, quests) and the level editor that belongs to it. It runs on its own as
`dangine.exe`, with the F12 engine menu, and knows nothing about any particular game.

**Sandbox** is the game built on top of it: a Quake-like dungeon crawler with RPG progression (levels
1 to 5, biomes, dungeons, a town, quests). It exists to drive the engine: every engine feature is
proven by something the game does, and anything generic it needs moves into the engine.

GPU requirements and graphics are decided per game; the engine provides the base: physics, rendering,
UI and tools.

## Theme, tone & aesthetic

Retro pixelated: Doom, RPGs, BBS, retro text-based RPGs. Minimal graphics, gameplay over
modernization. Runs fast, light workload.
