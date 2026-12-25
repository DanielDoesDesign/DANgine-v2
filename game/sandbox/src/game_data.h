#pragma once
// The sandbox's data tables: assets/data/<name>.csv (weapons, enemies, npcs), one row per thing,
// read by weapons.cpp and prefabs.cpp (see assets/data/README.md for the columns).
//
// Tables load on first use. In a development build they are read from the source tree
// (SANDBOX_SOURCE_ASSETS/data: the files you open in a spreadsheet), otherwise from the copy next
// to the executable. pollGameData() (every frame) reloads a table whose file changed on disk;
// the console's `data_reload` reloads them all. Readers cache what they derive from a table and
// rebuild when gameDataVersion() moves (any load or edit bumps it).
//
// Editing in memory (the editor's table window): change cells through gameTable(name)'s setters,
// then saveGameTable() writes the source tree copy and the copy next to the executable;
// reloadGameTable() reverts to the file.
#include <dangine/data_table.h>
#include <dangine/editor/data_tables_window.h>

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

// The tables, in display order: "weapons", "enemies", "npcs".
const std::vector<std::string>& gameTableNames();
// A table by name (loaded on first use; an empty table if its file is missing or broken, logged).
// nullptr for an unknown name. The pointer stays valid for the program's life.
dangine::DataTable* gameTable(std::string_view name);
// Where the tables are read from (source tree in development builds, else next to the executable).
std::filesystem::path gameDataDir();
// The file a table is read from.
std::filesystem::path gameTablePath(std::string_view name);
// Sum of every table's version: changes whenever any table is loaded or edited.
std::uint64_t gameDataVersion();

// Reads one table from its file again (discarding unsaved edits). `message` says what happened.
bool reloadGameTable(std::string_view name, std::string& message);
// Reloads every table; returns how many loaded.
int reloadGameData();
// Writes a table to the source tree (if there is one) and next to the executable.
bool saveGameTable(std::string_view name, std::string& message);
// Hot reload: checks the files' times (at most twice a second) and reloads changed ones.
void pollGameData();

// Console: data_tables, data_reload, data_get, data_set, data_save.
void registerGameDataCommands();
// The tables for the editor's Data tables window (the weapons' attack columns pick a clip of the attack library).
dangine::DataTableSource gameDataSource();
