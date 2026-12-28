# Input: bindings, controllers and commands

Status: **steps 1 to 3 done** (the baseline). Guide: `docs/engine/input.md`. Agreed with the user on 2026-12-28.

## Where it starts

- Agents already run on intents: each tick a controller writes the agent's `Intent` (move, yaw, run,
  jump, aim, up to 32 named actions), and the movement rules and the body act on it (`agent.h`).
- Squadfare builds the player's intent from raw keys (`playerIntent`), and about 11 other game files
  read keys directly through `sf_key_*` key cvars. There are no commands, no queue, no controller.
- Bindings are `bind_*` cvars (`bindings.h`), shown in the editor's "Editor controls" window
  (Controls... in Quick Edit and in the studio's Edit menu). F1 and F12 are fixed keys in the engine
  loop; F4 (`bind_edit`) and F10 (`bind_studio`) are bindings in the game's list.

## Steps

1. **Engine bindings (engine).** F12 > Settings gets a **Bindings** page: F1 (debug overlay), F4
   (Quick Edit), F10 (the studio), F12 (the engine menu). Keyboard only, kept in
   `engine_settings.json`. The engine loop reads the bound keys. The engine menu key cannot be left
   unbound. F11, F2 and the console key stay fixed. **Done:** `BindingDef::engine`,
   `registerEngineBindings`, `boundKey(Act)` (works without `registerBindings`); the page takes the
   next key while it waits (`engineBindingCapture`: the engine keys do nothing then).
2. **Studio settings (editor).** The studio's Settings window gets two pages: **Editor controls**
   (the editor's own keys, keyboard only) and **Game controls** (the game's input actions, two
   columns: Keyboard and Controller). The right-click mode moves to the **Editor** page. The
   "Editor controls" window and both Controls... items go: Quick Edit stays light. **Done:**
   `SettingsPage::wide` (a page drawn as one table), `Editor::bindingsTable`; the Controller column
   waits for step 3.
3. **Input actions and commands (engine core; the game registers meaning).**
   - Each game registers its input actions: name, button or axis, default key, default controller
     button. Squadfare's `game_keys.cpp` becomes that list (no more `sf_key_*` cvars); the Game
     controls page is built from it.
   - A player input manager owns the SDL keyboard, mouse and gamepad reading (SDL3's gamepad API).
     It turns bindings into commands each tick, and tracks the **current input mode** (keyboard or
     controller) from the last input; a helper gives an action's label in that mode for tooltips.
   - Commands are small serializable records (player, action, pressed / released / axis value,
     tick); each action's handler applies one to the agent's intent: the command pattern, kept as
     data so a network packet can carry it later.
   - Commands queue per player; the agent's "player" controller drains the queue at the tick.
   - Squadfare's `playerIntent` and the key readers move onto actions and the intent. Menus and Quick
     Edit keys stay on direct input.
   - MCP `input_inject` gets controller buttons, for tests without a pad.
   - **Done:** the controller as keys (`Key::PadSouth`..., "Pad South"), `Input::inputMode`,
     `bindingLabel`, `<cvar>_pad` controller bindings, `input_commands.h` (InputCommand, ActionState,
     queueCommand, runCommands, intentFromActions); Squadfare's readers on the intent or
     `playerActions`. MCP needed nothing new: `input_inject` takes the controller's key names.
     Still raw keys: the gun slots 1-3, the wheel's arm pitch, the camera's Up / Down pitch,
     placement's click and Esc, the observer's click, R to restart (UI and debug keys). Later: analogue
     sticks (move and aim), controller labels per pad type (A / Cross), more than one local player.

Each step is tested over MCP before the next.

## The direction (record only, not built yet)

- Each player (local now, networked later) has an input object that **possesses** an agent, making
  it a controlled actor, and passes it intent. A player may control other things too: other modes
  (an RTS-style economy, ...). Multiplayer is the end goal.
- Spawning a level sets up the teams, and the teams create these controllers (players).
- Enemy AI may be run by a **CPU player** at a higher level.
