#pragma once
// The "Data tables" window: a spreadsheet view of the game's data tables (the sandbox:
// assets/data/weapons.csv, enemies.csv, npcs.csv), one tab per table. Cells edit the game's
// tables in place, so the running game picks a change up at once; edited cells stay highlighted
// until saved. Save (Ctrl+S while the window has focus) writes through the game; Revert reads the
// file again. A file changed outside the editor (a spreadsheet program) reloads by itself, unless
// the table has unsaved edits: then a notice offers Reload or Keep mine.
//
// The engine's editor shows the tables in the studio's Tables tab and Quick Edit's Quick tables;
// the floating window (dataTablesWindow, `ed_tables open`) is drawn only by the parked sandbox. Console commands go through the same edits as the window:
// `ed_tables`, `table_set`, `table_row`, `table_save`, `table_revert`, `table_undo`.
#include <dangine/data_table.h>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// The game's tables, as the window sees them.
struct DataTableSource {
    std::function<const std::vector<std::string>&()> names;            // in display order
    std::function<DataTable*(std::string_view name)> table;            // null for an unknown name
    std::function<std::filesystem::path(std::string_view name)> path;  // the file a table is read from
    std::function<bool(std::string_view name, std::string& message)> save, reload; // write it out; read it again
    // Optional: writes the given table as the file, leaving the game's table alone (one row saved).
    std::function<bool(std::string_view name, const DataTable& table, std::string& message)> write;
    std::function<std::filesystem::path()> helpFile; // optional: markdown column descriptions ("## <table>", "| `col` | text |")
    // Optional: the values a column's cells pick from (a combo instead of a text field); empty: none.
    std::function<const std::vector<std::string>&(std::string_view table, std::string_view column)> choices;
    // Optional: the table as its file(s) hold it, as CSV text (a table in a folder of files); without it
    // the file at path() is read.
    std::function<bool(std::string_view name, std::string& out)> fileText;
};

// The game's tables, console commands and watches (ed_tables_open, ed_tables_dirty). Once, at start-up.
void registerDataTablesCommands(DataTableSource tables);
// The same on the engine's table store (data_tables.h: every assets/data/*.csv), the standard: the
// editor host calls it when the game registered no source of its own.
void registerDataTablesCommands();
bool dataTablesRegistered();
// The tables (a tab each) inside the current window: the studio's Tables tab docks them.
void dataTablesContents();
// The selected row as a form (a field per column, its description), with Save / Revert / Undo:
// the Tables tab's side panel.
void dataTablesRowPanel();
// One row of a table as the same form, for an inspector (the Agents and Weapons tabs): a field per
// column, with the table's Save / Revert / Undo. An edit changes the live table (the game takes it at
// once), not saved until Save. A note when the table or the row is not there.
// Only the columns that start with `columns`, when given: one component of a prefab ("GunAim.").
void dataTablesRowForm(std::string_view table, std::string_view row, std::string_view columns = {});
// The pinned rows (the tick in the Tables tab), every table's, editable: Quick Edit's Quick tables panel.
void dataTablesQuickPanel();
// A menu item (the studio's View menu, Quick Edit's menu) that opens and closes the window.
void dataTablesMenuItem();
// Draws the window while it is open (every frame, inside the ImGui pass).
void dataTablesWindow();
// Save (bakes the table's cell tweaks into its CSV) and Revert (drops them), as the window's buttons.
bool dataTablesSave(std::string_view table, std::string& message);
bool dataTablesRevert(std::string_view table, std::string& message);
// Saves one row: the file takes that row's cells as they are now (its other rows as they were), and
// the row's cell tweaks go. The Tweaks panel's Save row. False for a row the file does not have yet.
bool dataTablesSaveRow(std::string_view table, std::string_view row, std::string& message);
// Quick tables shown in play too (its tick; editor_settings.json "quick_tables_in_play").
bool quickTablesInPlay();
void setQuickTablesInPlay(bool on);
bool dataTablesOpen();
void setDataTablesOpen(bool open);

} // namespace dangine
