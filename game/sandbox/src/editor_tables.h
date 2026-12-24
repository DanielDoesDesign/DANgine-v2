#pragma once
// The "Data tables" window: a spreadsheet view of the game's data tables (game_data.h:
// assets/data/weapons.csv, enemies.csv, npcs.csv), one tab per table. Cells edit the game's
// tables in place, so the running game picks a change up at once; edited cells stay highlighted
// until saved. Save (Ctrl+S while the window has focus) writes the source tree copy and the copy
// next to the executable; Revert reads the file again. A file changed outside the editor (a
// spreadsheet program) reloads by itself, unless the table has unsaved edits: then a notice
// offers Reload or Keep mine.
//
// Opened from the studio's View menu, the in-game edit mode window, or the console
// (`ed_tables open`). Console commands go through the same edits as the window:
// `ed_tables`, `table_set`, `table_row`, `table_save`, `table_revert`, `table_undo`.

// Console commands and watches (ed_tables_open, ed_tables_dirty). Once, at start-up.
void registerDataTablesCommands();
// A menu item (studio: View menu) that opens and closes the window.
void dataTablesMenuItem();
// A button (the in-game edit mode window) that opens and closes the window.
void dataTablesButton();
// Draws the window while it is open (every frame, inside the ImGui pass).
void dataTablesWindow();
