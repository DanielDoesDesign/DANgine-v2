# Story: dialogue, conversations, quests and errands {#story}

The engine runs people talking, branching conversations, quests and an autopilot that can play
through them. A game supplies the content as data files and registers what its rewards and special
actions mean (`StoryHooks`, see @ref scene). Everything here works on world **flags**
(`scene.flags`): plain strings such as `"cleared:crypt"` or `"quest:crypt:done"`, set by bosses,
quests and conversations, and read by sealed doors, quests and conversation conditions.

## Dialogue (`dialogue.h`, `speech_bubble.h`)

An entity speaks while it has a `Speech` component. `dialogueSystem` types the line out, holds it
for a time based on its length, then moves to the next. `drawDialogue` draws pixel speech bubbles
over speakers' heads on the UI canvas: chunky like the HUD and always facing the camera. Distant or
hidden speakers fade out. The player's own lines show as a subtitle box. Callers use only `say`,
`sayLine`, `isSpeaking`, `stopSpeaking` and `advanceSpeech` (E: finish typing, then the next line).
Bubble layout (`layoutSpeechBubble`) is pure and unit tested.

## Conversations (`conversation.h`)

Who says what, what the player may answer, and what it changes. Conversations are data, in a game's
`assets/dialogue/*.json`. An id is `"<file>/<name>"`, and talking to an NPC (E) starts
`"<npc id>/talk"`. Lines can have conditions on flags (`"if"`), choices that jump (`"goto"`), and
effects (`"do"`): set or clear flags, `give` an item, run the quest step. A game declares its own
effects with `addConversationEffect`; the sandbox adds `shop`. The console, cutscenes and NPCs all
drive the same thing.

## Quests (`quests.h`)

Quests are a game's `assets/quests.json`. An NPC offers a quest once its `requires` flag is set, it
completes when its `goal` flag is set (usually by a boss dying), and talking to the giver again
hands out the reward through `story.reward`. Dungeon doors can be `Sealed` until a quest is
accepted. `questJournal` gives the text for a journal screen.

## Errands (`errands.h`)

A small autopilot, so that scripts and demos can play the game for real: the player's own movement
and path-finding, no teleports. One errand runs at a time (`scene.errand`). Built in:
`visit <npc>` walks up to a person and talks to them, and `enter <level>` walks into the door that
leads there. A game adds kinds with `addErrandKind`. The sandbox adds `hunt`, which fights its way
to a boss with the best weapon. `scenario.playthrough` plays the sandbox from level 1 to 5 with
errands alone.

## Where to start reading

`dialogue.h`, `conversation.h` (the file format is at its top), `quests.h`, `errands.h`. On the game
side: `game_context.cpp` (the hooks) and `game_errands.cpp`. Tests: `test_speech_bubble.cpp`,
`test_conversation.cpp`; scenarios `dialogue`, `town_services`, `progression`, `playthrough`.
