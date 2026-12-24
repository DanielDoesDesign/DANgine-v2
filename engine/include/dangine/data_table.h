#pragma once
// Data tables: CSV files with a header row whose first column is `id`, one row per thing
// (a weapon, a monster, a person). Games keep tunable numbers in them so they can be edited in a
// spreadsheet (Excel, LibreOffice, Google Sheets) or in the editor, and hot reloaded.
//
// Format: RFC 4180 (comma separated; a field with a comma, quote or line break is "quoted", a
// quote inside doubled ""), UTF-8 (a leading byte order mark is kept). Every cell is text; the
// typed getters parse it and fall back to a default when the column is missing, the cell is
// empty or the text is not a number. Saving keeps the column order, the row order, the line
// ending style (CRLF or LF) and the BOM of the file it was loaded from, and quotes only the
// fields that need it, so a load-save round trip of a tidy file changes nothing.
//
//   dangine::DataTable t;
//   std::string error;
//   if (!t.load("assets/data/weapons.csv", error)) log::warn("{}", error);
//   const int row = t.findRow("sword");
//   const float damage = t.getFloat(row, "damage", 10.0f); // row -1 also gives the default
//
// FileWatcher polls a file's modification time for hot reload.
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

class DataTable {
public:
    // Reads and parses a CSV file (replaces the contents; the table remembers the path).
    bool load(const std::string& path, std::string& error);
    // Parses CSV text (replaces the contents). Fails on an empty header, a first column that is
    // not `id`, or an unclosed quote. Short rows are padded with empty cells; extra cells dropped.
    bool parse(std::string_view text, std::string& error);
    // The table as CSV text, in the loaded file's style (see the top of this header).
    std::string serialize() const;
    // Writes serialize() to `path` ("" = the path it was loaded from).
    bool save(const std::string& path, std::string& error) const;
    // The file it was loaded from ("" if parsed from text).
    const std::string& path() const { return path_; }

    // Bumped by every change (load, parse, setters, row and column edits): readers that cache
    // values derived from the table compare it with the version they built from.
    std::uint64_t version() const { return version_; }

    // ---- Columns (column 0 is always `id`) ----
    int columnCount() const { return static_cast<int>(columns_.size()); }
    const std::string& columnName(int column) const;
    // The column's index, or -1.
    int findColumn(std::string_view name) const;
    // Appends a column (every row gets `value`); returns its index, or the existing one's.
    int addColumn(std::string_view name, std::string_view value = {});
    // Removes a column (never `id`). False if not found.
    bool removeColumn(std::string_view name);
    // Renames a column (never `id`, never to an existing name).
    bool renameColumn(int column, std::string_view name);

    // ---- Rows ----
    int rowCount() const { return static_cast<int>(rows_.size()); }
    // The row with this id (the first, if repeated), or -1.
    int findRow(std::string_view id) const;
    // The row's id ("" for an out-of-range row).
    const std::string& id(int row) const;
    // Appends a row with this id and empty cells; returns its index.
    int addRow(std::string_view id);
    // Inserts a copy of `row` right after it, with id `newId`; returns its index (-1: bad row).
    int duplicateRow(int row, std::string_view newId);
    // Removes a row. False if out of range.
    bool removeRow(int row);
    // Moves a row to position `to` (rows in between shift). False if either is out of range.
    bool moveRow(int from, int to);

    // ---- Cells as text ----
    // The cell's text ("" when the row or column is out of range).
    const std::string& cell(int row, int column) const;
    // Sets a cell (ignored when out of range). Column 0 sets the row's id.
    void setCell(int row, int column, std::string_view value);
    // True when the row exists, the column exists and the cell is not empty.
    bool has(int row, std::string_view column) const;

    // ---- Typed getters: `fallback` when the row or column is missing, the cell is empty or
    // the text does not parse. ----
    std::string getString(int row, std::string_view column, std::string_view fallback = {}) const;
    float getFloat(int row, std::string_view column, float fallback = 0.0f) const;
    int getInt(int row, std::string_view column, int fallback = 0) const;
    // 1/0, true/false, yes/no, on/off (any case).
    bool getBool(int row, std::string_view column, bool fallback = false) const;

    // ---- Typed setters (the column is added if missing; ignored for a bad row) ----
    void setString(int row, std::string_view column, std::string_view value);
    // Shortest text that reads back as the same float ("18", "0.55").
    void setFloat(int row, std::string_view column, float value);
    void setInt(int row, std::string_view column, int value);
    void setBool(int row, std::string_view column, bool value); // "1" / "0"

    // Number formatting used by setFloat (exposed for editors that write cells as text).
    static std::string formatFloat(float value);

private:
    std::string path_;
    std::vector<std::string> columns_;
    std::vector<std::vector<std::string>> rows_; // each the width of columns_
    bool crlf_ = false;        // the file's line ending
    bool bom_ = false;         // it started with a UTF-8 byte order mark
    bool finalNewline_ = true; // its last line ended with a line break
    std::uint64_t version_ = 0;
};

// Notices when a file changes on disk by polling its modification time (cheap: one stat).
class FileWatcher {
public:
    FileWatcher() = default;
    explicit FileWatcher(std::filesystem::path path) { watch(std::move(path)); }
    // Watches `path`, taking its current time as seen.
    void watch(std::filesystem::path path);
    const std::filesystem::path& path() const { return path_; }
    // True once per change since the last call (or since watch / markSeen). A missing file
    // is not a change; it appearing again is.
    bool changed();
    // Takes the current time as seen (after writing the file yourself).
    void markSeen();

private:
    std::filesystem::path path_;
    std::filesystem::file_time_type seen_{};
    bool exists_ = false;
};

} // namespace dangine
