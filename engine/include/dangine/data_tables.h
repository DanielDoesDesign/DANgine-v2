#pragma once
// The game's data tables, owned by the engine: every assets/data/<name>.csv, found by itself, so any
// game gets the studio's Tables tab and live edits without registering anything.
//
//   const DataTable* mobs = dataTable("mobs");                 // loaded on first use (null: no file)
//   onDataTableChanged("mobs", [](const DataTable& t) { ... }); // runs now, and after every change
//
// A table can also live in a folder of files, one per row (bindTableToFiles): an archetype, a gun, a
// projectile each in its own JSON file, like a Godot resource, gathered back into a table here so the
// readers, the Tables tab and live edits work the same.
//
// A table is read from the source tree when the game set one (setSourceAssets: edits there show at
// once), else from next to the executable; saving writes both. Readers that copy values out of a
// table (into a game struct) register onDataTableChanged so an edit in the studio reaches them;
// pollDataTables, every frame, runs the callbacks of tables whose version moved.
#include <dangine/data_table.h>
#include <dangine/reflect.h>

#include <nlohmann/json_fwd.hpp>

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
// The file a table is read from (a folder of files: the folder).
std::filesystem::path dataTablePath(std::string_view name);
// Writes the table to the source tree (when set) and next to the executable.
bool saveDataTable(std::string_view name, std::string& message);
// Writes `table` as the table's file (source tree and next to the game) without touching the store:
// the tables window saves one row this way (the file's other rows as they were).
bool writeDataTable(std::string_view name, const DataTable& table, std::string& message);
// The table from a folder of files instead of a CSV: every assets/<folder>/<id>.json holding a
// `section` object (or, with section "", the file's top level) is a row, its id the file's name; the
// section's values are the columns (text, numbers, true/false; lists and objects are not columns and
// stay in the file). Saving writes each row's section back into its file, the rest of the file kept
// (only files whose section changed are written). A table already loaded is read again from the files.
void bindTableToFiles(std::string_view name, std::string_view folder, std::string_view section);
// The same for a folder of prefab files (prefab_files.h, whose addPrefabFolder calls this): a column per
// component field, "Health.max", a vector's cell as "1;0.5;0". Filling in a cell of a component the prefab
// lacks adds that component when the table is saved; emptying one puts the field back to its C++ default.
void bindTableToPrefabs(std::string_view name, std::string_view folder);
// That row's cells onto a prefab file's components.
void rowIntoComponents(const DataTable& table, int row, nlohmann::ordered_json& components);
// Whether the table is bound to a folder of files (bindTableToFiles, bindTableToPrefabs).
bool dataTableInFiles(std::string_view name);
// The table as its file(s) hold it now, as CSV text, without touching the loaded table (the Tables tab
// tells a reload from an edit by it). False when there is nothing to read.
bool dataTableFileText(std::string_view name, std::string& out);
// Reads the table from its file again.
bool reloadDataTable(std::string_view name, std::string& message);
// Calls `fn` with the table now (when it loads) and again after every change.
void onDataTableChanged(std::string_view name, std::function<void(const DataTable&)> fn);
// Runs the callbacks of the tables that changed since the last call (the engine, every frame).
void pollDataTables();

// A column whose cells pick from a named choice list (prefabs.h's registerParamChoices): the row form
// and the Tables tab show a dropdown for it instead of a text field.
//   setTableColumnChoices("visuals", "visual_id", "characters");
void setTableColumnChoices(std::string_view table, std::string_view column, std::string_view list);
// The choice list a column picks from; "" none.
std::string tableColumnChoices(std::string_view table, std::string_view column);

// A column whose cells hold an asset file's path: the row form and the Tables tab show the editor's
// resource picker for it (editor/asset_picker.h), listing only `kinds` (comma-separated: image, sheet,
// model, sound). It takes the place of a choice list.
//   setTableColumnAsset("visuals", "legs_sheet", "sheet");
void setTableColumnAsset(std::string_view table, std::string_view column, std::string_view kinds);
// The kinds an asset column takes; "" when it is not one.
std::string tableColumnAsset(std::string_view table, std::string_view column);

// A column the row form shows only while another column of the row holds one of `values`
// (comma-separated): the fields of the choice made.
//   setTableColumnShownWhen("visuals", "legs_sheet", "system", "three_piece");
void setTableColumnShownWhen(std::string_view table, std::string_view column, std::string_view whenColumn, std::string_view values);
// Whether the row form shows `column` of a row whose cells `cell(column)` reads.
bool tableColumnShown(std::string_view table, std::string_view column, const std::function<std::string(std::string_view)>& cell);

// A column the row form shows greyed out, not editable (not built yet); `note` is its tooltip.
void setTableColumnLocked(std::string_view table, std::string_view column, std::string_view note);
// The locked note of a column; "" when it is editable.
std::string tableColumnLocked(std::string_view table, std::string_view column);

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
