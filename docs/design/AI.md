# AI decision making (backlog) {#ai_design}

**Not started.** A backlog for after M15. Which parts go in the engine and which in the game is the
user's call, decided before any of it is built (CLAUDE.md).

## Goal

Allies, NPCs and enemies that make decisions instead of hopping around the player. The player can recruit
companions into a party.

## Direction (from the 2026-12-25 discussion)

- **GOAP (goal-oriented action planning)** for allies, NPCs and enemies alike.
  - Each character has goals (stay alive, protect the leader, kill the target, flee, follow, rest, trade, ...) and
    actions with preconditions, effects and costs (move to, attack, take cover, use a potion, call for help, pick up,
    open a door, ...).
  - A planner picks the cheapest chain of actions that meets the most important goal, and replans when the world
    changes.
- **Recruiting:** NPCs can join the player's team: they follow, fight alongside and obey simple orders.
  This probably ties into conversations (dialogue choices) and progression.
- **Same machinery, different goals:** enemies, allies and town NPCs share the planner and differ only in their goals
  and actions, which fits composition over inheritance (components + systems, data-driven goal and action tables).

## Things to decide later

- **Planner budget:** plans could be computed on the job system (dangine/jobs.h) and applied on the main thread.
- **Integration:** how it fits the existing Brain component and brainSystem, path-finding and sleeping (sleep.h).
- **Perception:** sight and hearing, and how memory of last-seen positions works.
- **Orders for companions:** UI and keys.
- **Tests:** scenarios that check behaviour (an ally heals when low, an enemy flees, a recruit follows through a door).
