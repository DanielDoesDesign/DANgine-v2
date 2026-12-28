# Input {#input}

Keys, controllers, bindings and the commands a player's actions become.

Headers: `dangine/input.h`, `dangine/bindings.h`, `dangine/input_commands.h`. Plan and direction:
`docs/design/INPUT.md`.

## Keys and the controller

`Input` (`input()`) holds the keyboard and the mouse buttons by USB HID code (SDL scancodes), and the
first connected controller (SDL3 gamepad) as keys too: its buttons by position (`Key::PadSouth` is A
on an Xbox pad, Cross on a PlayStation one), the sticks' directions and the triggers past half way
(`Key::PadLeftStickUp`, `Key::PadRightTrigger`). Names: "Pad South", "Pad LB", "Pad LS Up", "Pad RT"
(`keyName`, `keyFromName`). So bindings, "press a key" capture and MCP `input_inject` work the same
for a controller. `isPadKey` tells them apart.

**The input mode** is the last input's kind: a key, a mouse button or a mouse move is `Keyboard`; a
controller button or stick is `Controller` (`Input::inputMode`, watch `input_mode`).
`bindingLabel(action)` names an action's key, or its controller button in controller mode: hints
and tooltips use it.

## Bindings

Each binding (`BindingDef`) is a cvar holding a key name, and the game's and the movement bindings
also a controller cvar `<cvar>_pad`. Three groups:

| Group | Examples | Rebound in | Kept in |
|---|---|---|---|
| the engine's (`engine`) | F1 overlay, F4 Quick Edit, F10 studio, F12 engine menu | F12 > Settings > Bindings (keyboard) | `engine_settings.json` |
| the editor's (`editor`) | noclip, fly up and down (the noclip body and the fly camera), gizmo keys, nudge | the studio's Settings > Editor controls (keyboard) | `editor_settings.json` |
| the game's and movement | WASD, jump, run; Squadfare's fire, dodge... | the studio's Settings > Game controls (Keyboard and Controller columns) | `editor_settings.json` (`game_keys`) |

A game registers its actions once: `registerBindings({{.cvar = "sf_key_fire", .label = "Fire",
.key = "Mouse 1", .pad = "Pad RT", .intent = "shoot"}, ...})`, which returns an `Action` for each.
The engine menu key falls back to F12 when its binding is empty, so the menu stays reachable.

## Commands

Each fixed tick, before the game's update, the engine turns the local player's bound actions into
**commands** (`InputCommand`: player, action, Press or Release, tick): plain data, the command
pattern. They queue per player (`queueCommand`; later the network adds remote players' here) and
`runCommands` executes them into each player's **ActionState**, the player's input object: what is
held, and what was pressed this tick (`playerActions(player)`).

What the player controls gets them through its **intent**: `intentFromActions` fills a
`PlayerInput` (move from forward / back / left / right, jump, run, and each action that names an
intent action) for the agent it possesses (@ref agents). Things that belong to the player rather
than an agent (its camera, its zoom) read its `ActionState`. Menus, Quick Edit and the editor keep
reading `Input` directly.

Squadfare: its actions are `agents/input/game_keys.cpp`. The player's controller writes the intent
from them (`playerIntent`); the guns, placement, interaction and carry read the player agent's
intent (`localIntent`); the camera turn and zoom read `playerActions(0)` (`gameActions`).

Console `input_actions` lists the actions held and the last tick's commands; watches `input_mode`,
`input_controller`.
