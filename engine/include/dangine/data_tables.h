#pragma once
// The game's data tables, owned by the engine: every assets/data/<name>.csv, found by itself, so any
// game gets the studio's Tables tab and live edits without registering anything.
//
//   const DataTable* mobs = dataTable("mobs");                 // loaded on first use (null: no file)
//   onDataTableChanged("mobs", [](const DataTable& t) { ... }); // runs now, and after every change
//
// A table is read from the source tree when the game set one (setSourceAssets: edits there show at
// once), else from next to the executable; saving writes both. Readers that copy values out of a
// table (into a game struct) register onDataTableChanged so an edit in the studio reaches them;
// pollDataTables, every frame, runs the callbacks of tables whose version moved.
#include <dangine/data_table.h>

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// Every CSV in the data folder, by name (no ".csv"), sorted.
std::vector<std::string> dataTableNames();
// The table, loaded on first use; null when there is no such file or it does not parse (logged).
DataTable* dataTable(std::string_view name);
// The file a table is read from.
std::filesystem::path dataTablePath(std::string_view name);
// Writes the table to the source tree (when set) and next to the executable.
bool saveDataTable(std::string_view name, std::string& message);
// Reads the table from its file again.
bool reloadDataTable(std::string_view name, std::string& message);
// Calls `fn` with the table now (when it loads) and again after every change.
void onDataTableChanged(std::string_view name, std::function<void(const DataTable&)> fn);
// Runs the callbacks of the tables that changed since the last call (the engine, every frame).
void pollDataTables();

} // namespace dangine
