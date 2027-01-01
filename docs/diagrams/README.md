# Diagrams

Pictures of how the parts fit, for reading at a glance where the generated docs list everything. Each
page is Markdown with [Mermaid](https://mermaid.js.org/) blocks: class diagrams (UML), flowcharts,
state and sequence diagrams, written as text and drawn by the viewer.

**Viewing:** open a page in VS Code and press `Ctrl+Shift+V` (or `Ctrl+K V` for a side-by-side
preview). VS Code's preview needs the extension *Markdown Preview Mermaid Support*
(`bierner.markdown-mermaid`), recommended in `.vscode/extensions.json`. GitHub draws the same blocks.

**Writing (also for Claude):**

- One page per topic: `docs/diagrams/<topic>.md`. Start with one sentence on what it shows, then the
  diagrams from the widest to the narrowest, each with a line or two under it.
- Name real types, files and functions, so a box leads to the code; keep a diagram to about 15 boxes
  and split it when it grows.
- Engine and game apart: the engine's boxes in an `Engine` group, the game's in a `Squadfare` group.
- A diagram is checked against the code when it is written; it says the date. When the code moves on,
  fix the page or mark it out of date at the top.

| Page | What it shows |
|---|---|
| [agents.md](agents.md) | what an agent is (the engine's slots, the game's components), one tick of an agent, the four kinds the factory builds, the brains' states, death and respawn |
| [source_agent.md](source_agent.md) | the source game's agent (Godot), the reference the port follows: the shell and its slots, agent types, archetypes, the factory, creation order, the intent, signals |
| [mob_sprites.md](mob_sprites.md) | the mob sprite pipeline: parts, assemble, animate, render frames, check frames, pack, review; where each stage is checked |
