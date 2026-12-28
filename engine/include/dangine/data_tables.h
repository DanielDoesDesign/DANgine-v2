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
#include <dangine/reflect.h>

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
// Writes `table` as the table's file (source tree and next to the game) without touching the store:
// the tables window saves one row this way (the file's other rows as they were).
bool writeDataTable(std::string_view name, const DataTable& table, std::string& message);
// Reads the table from its file again.
bool reloadDataTable(std::string_view name, std::string& message);
// Calls `fn` with the table now (when it loads) and again after every change.
void onDataTableChanged(std::string_view name, std::function<void(const DataTable&)> fn);
// Runs the callbacks of the tables that changed since the last call (the engine, every frame).
void pollDataTables();

// The reflected struct a table's rows read into (a column per field): the tables window types its
// cells by it. tableRows registers it; a game reading rows itself calls reflectTable.
void reflectTable(std::string_view name, const TypeInfo& type);
const TypeInfo* tableType(std::string_view name); // null: none registered

// A reflected struct per row (reflect.h's readRow: a column per field, missing columns and empty
// cells keep the C++ default); `extra` reads what reflection does not (lists, several columns into
// one field, defaults that depend on the row).
template <class T>
std::vector<T> readRows(const DataTable& table, const std::function<void(T&, const DataTable&, int row)>& extra = {}) {
    std::vector<T> out;
    out.reserve(static_cast<std::size_t>(table.rowCount()));
    for (int row = 0; row < table.rowCount(); ++row) {
        T& v = out.emplace_back();
        readRow(table, row, v);
        if (extra) extra(v, table, row);
    }
    return out;
}

// A table's rows as reflected structs (readRows), kept in step with the table: refilled after every
// change. The vector is the same object for the whole run (one per T); its elements are replaced.
template <class T>
const std::vector<T>& tableRows(std::string_view name, std::function<void(T&, const DataTable&, int row)> extra = {}) {
    static std::vector<T> rows;
    static const bool tracked = [&] {
        if (const TypeInfo* type = typeOf<T>()) reflectTable(name, *type);
        onDataTableChanged(name, [extra](const DataTable& t) { rows = readRows<T>(t, extra); });
        return true;
    }();
    (void)tracked;
    return rows;
}

} // namespace dangine
