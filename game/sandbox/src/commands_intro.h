#pragma once
// The game's half of docs/COMMANDS.md (writeCommandDoc, command_doc.h): the sandbox's keys and
// notes. The engine writes the page's top, the console and the engine's own keys.

inline constexpr const char* kCommandsIntro = R"(# Sandbox game

## Keys
| Key | Does |
|---|---|
| Left mouse | attack with the held weapon |
| Right mouse | second attack |
| 1-9, mouse wheel | choose a weapon (number keys buy instead while a shop is open) |
| E | use / talk / leave a shop |
| Q | drink a potion |
| Esc | menu (pauses the game) |
| F3 | debug screen (wireframe, god mode, no clip, infinite ammo, ...) |

## Debug
The debug screen (Esc > Debug, or F3) and these commands: `god`, `infammo`, `freeze`,
`wireframe`, `giveall`, `heal`, `maxlevel`, `killall`. Settings: `set <name> <value>`, e.g.
`set sb_fov 90`; the Settings screen saves its own to `settings.json`.
)";
