#include "dangine/data_table.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <sstream>
#include <system_error>

namespace dangine {

namespace {

const std::string kEmpty;

bool equalsNoCase(std::string_view a, std::string_view b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

std::string_view trimmed(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
    return s;
}

// A field needs quotes when it holds a separator, a quote, a line break, or edge spaces
// (which spreadsheets would otherwise trim).
bool needsQuotes(std::string_view f) {
    if (f.find_first_of(",\"\r\n") != std::string_view::npos) return true;
    return !f.empty() && (f.front() == ' ' || f.back() == ' ');
}

void writeField(std::string& out, std::string_view f) {
    if (!needsQuotes(f)) {
        out += f;
        return;
    }
    out += '"';
    for (char c : f) {
        if (c == '"') out += '"';
        out += c;
    }
    out += '"';
}

} // namespace

// ---- Parsing ------------------------------------------------------------------------------

bool DataTable::parse(std::string_view text, std::string& error) {
    std::vector<std::vector<std::string>> records;
    bool bom = false, crlf = false, finalNewline = false;
    if (text.starts_with("\xEF\xBB\xBF")) {
        bom = true;
        text.remove_prefix(3);
    }
    // RFC 4180 state machine. A record ends at an unquoted CR LF, LF or CR.
    std::vector<std::string> record;
    std::string field;
    bool inQuotes = false, fieldStarted = false, sawLineBreak = false;
    std::size_t i = 0;
    const auto endField = [&] {
        record.push_back(std::move(field));
        field.clear();
        fieldStarted = false;
    };
    const auto endRecord = [&] {
        endField();
        // A blank line (one empty field) is skipped.
        if (!(record.size() == 1 && record[0].empty())) records.push_back(std::move(record));
        record.clear();
    };
    while (i < text.size()) {
        const char c = text[i];
        if (inQuotes) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') {
                    field += '"';
                    i += 2;
                    continue;
                }
                inQuotes = false;
            } else {
                field += c;
            }
            ++i;
            continue;
        }
        if (c == '"' && !fieldStarted) {
            inQuotes = fieldStarted = true;
        } else if (c == ',') {
            endField();
        } else if (c == '\r' || c == '\n') {
            if (!sawLineBreak) crlf = c == '\r' && i + 1 < text.size() && text[i + 1] == '\n';
            sawLineBreak = true;
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            endRecord();
        } else {
            field += c; // text after a closing quote is kept as is (lenient)
            fieldStarted = true;
        }
        ++i;
    }
    finalNewline = !text.empty() && (text.back() == '\n' || text.back() == '\r');
    if (inQuotes) {
        error = "unclosed quote";
        return false;
    }
    if (fieldStarted || !field.empty() || !record.empty()) endRecord();
    if (records.empty() || records[0].empty() || (records[0].size() == 1 && records[0][0].empty())) {
        error = "no header row";
        return false;
    }
    std::vector<std::string> columns = std::move(records[0]);
    if (trimmed(columns[0]) != "id") {
        error = "the first column must be 'id' (found '" + columns[0] + "')";
        return false;
    }
    for (std::string& c : columns) c = std::string(trimmed(c));
    std::vector<std::vector<std::string>> rows(records.begin() + 1, records.end());
    for (auto& r : rows) r.resize(columns.size());
    columns_ = std::move(columns);
    rows_ = std::move(rows);
    bom_ = bom;
    crlf_ = crlf;
    finalNewline_ = finalNewline;
    ++version_;
    return true;
}

bool DataTable::load(const std::string& path, std::string& error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        error = path + ": cannot open";
        return false;
    }
    std::ostringstream s;
    s << f.rdbuf();
    if (!parse(s.str(), error)) {
        error = path + ": " + error;
        return false;
    }
    path_ = path;
    return true;
}

std::string DataTable::serialize() const {
    std::string out;
    if (bom_) out += "\xEF\xBB\xBF";
    const char* eol = crlf_ ? "\r\n" : "\n";
    const auto line = [&](const std::vector<std::string>& r, bool last) {
        for (std::size_t c = 0; c < r.size(); ++c) {
            if (c) out += ',';
            writeField(out, r[c]);
        }
        if (!last || finalNewline_) out += eol;
    };
    line(columns_, rows_.empty());
    for (std::size_t r = 0; r < rows_.size(); ++r) line(rows_[r], r + 1 == rows_.size());
    return out;
}

bool DataTable::save(const std::string& path, std::string& error) const {
    const std::string& to = path.empty() ? path_ : path;
    if (to.empty()) {
        error = "no file to save to";
        return false;
    }
    std::ofstream f(to, std::ios::binary | std::ios::trunc);
    if (!f) {
        error = to + ": cannot write";
        return false;
    }
    f << serialize();
    if (!f.good()) {
        error = to + ": write failed";
        return false;
    }
    return true;
}

// ---- Columns ------------------------------------------------------------------------------

const std::string& DataTable::columnName(int column) const {
    return column >= 0 && column < columnCount() ? columns_[static_cast<std::size_t>(column)] : kEmpty;
}

int DataTable::findColumn(std::string_view name) const {
    for (std::size_t c = 0; c < columns_.size(); ++c) {
        if (columns_[c] == name) return static_cast<int>(c);
    }
    return -1;
}

int DataTable::addColumn(std::string_view name, std::string_view value) {
    if (const int c = findColumn(name); c >= 0) return c;
    if (columns_.empty()) columns_.emplace_back("id"); // an empty table gets its id column first
    columns_.emplace_back(name);
    for (auto& r : rows_) r.emplace_back(value);
    ++version_;
    return columnCount() - 1;
}

bool DataTable::removeColumn(std::string_view name) {
    const int c = findColumn(name);
    if (c <= 0) return false;
    columns_.erase(columns_.begin() + c);
    for (auto& r : rows_) r.erase(r.begin() + c);
    ++version_;
    return true;
}

bool DataTable::renameColumn(int column, std::string_view name) {
    if (column <= 0 || column >= columnCount() || name.empty() || findColumn(name) >= 0) return false;
    columns_[static_cast<std::size_t>(column)] = std::string(name);
    ++version_;
    return true;
}

// ---- Rows ---------------------------------------------------------------------------------

int DataTable::findRow(std::string_view id) const {
    for (std::size_t r = 0; r < rows_.size(); ++r) {
        if (rows_[r][0] == id) return static_cast<int>(r);
    }
    return -1;
}

const std::string& DataTable::id(int row) const { return cell(row, 0); }

int DataTable::addRow(std::string_view id) {
    if (columns_.empty()) columns_.emplace_back("id");
    rows_.emplace_back(columns_.size());
    rows_.back()[0] = std::string(id);
    ++version_;
    return rowCount() - 1;
}

int DataTable::duplicateRow(int row, std::string_view newId) {
    if (row < 0 || row >= rowCount()) return -1;
    std::vector<std::string> copy = rows_[static_cast<std::size_t>(row)];
    copy[0] = std::string(newId);
    rows_.insert(rows_.begin() + row + 1, std::move(copy));
    ++version_;
    return row + 1;
}

bool DataTable::removeRow(int row) {
    if (row < 0 || row >= rowCount()) return false;
    rows_.erase(rows_.begin() + row);
    ++version_;
    return true;
}

bool DataTable::moveRow(int from, int to) {
    if (from < 0 || from >= rowCount() || to < 0 || to >= rowCount()) return false;
    if (from == to) return true;
    std::vector<std::string> r = std::move(rows_[static_cast<std::size_t>(from)]);
    rows_.erase(rows_.begin() + from);
    rows_.insert(rows_.begin() + to, std::move(r));
    ++version_;
    return true;
}

// ---- Cells --------------------------------------------------------------------------------

const std::string& DataTable::cell(int row, int column) const {
    if (row < 0 || row >= rowCount() || column < 0 || column >= columnCount()) return kEmpty;
    return rows_[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
}

void DataTable::setCell(int row, int column, std::string_view value) {
    if (row < 0 || row >= rowCount() || column < 0 || column >= columnCount()) return;
    std::string& c = rows_[static_cast<std::size_t>(row)][static_cast<std::size_t>(column)];
    if (c == value) return;
    c = std::string(value);
    ++version_;
}

bool DataTable::has(int row, std::string_view column) const { return !trimmed(cell(row, findColumn(column))).empty(); }

std::string DataTable::getString(int row, std::string_view column, std::string_view fallback) const {
    const int c = findColumn(column);
    if (c < 0 || row < 0 || row >= rowCount() || cell(row, c).empty()) return std::string(fallback);
    return cell(row, c);
}

float DataTable::getFloat(int row, std::string_view column, float fallback) const {
    const std::string_view s = trimmed(cell(row, findColumn(column)));
    if (s.empty()) return fallback;
    float v = 0.0f;
    const char* begin = s.data() + (s.front() == '+' ? 1 : 0);
    const auto [end, ec] = std::from_chars(begin, s.data() + s.size(), v);
    return ec == std::errc() && end == s.data() + s.size() ? v : fallback;
}

int DataTable::getInt(int row, std::string_view column, int fallback) const {
    const std::string_view s = trimmed(cell(row, findColumn(column)));
    if (s.empty()) return fallback;
    int v = 0;
    const char* begin = s.data() + (s.front() == '+' ? 1 : 0);
    const auto [end, ec] = std::from_chars(begin, s.data() + s.size(), v);
    if (ec == std::errc() && end == s.data() + s.size()) return v;
    const float f = getFloat(row, column, static_cast<float>(fallback)); // "3.0" reads as 3
    return static_cast<int>(f);
}

bool DataTable::getBool(int row, std::string_view column, bool fallback) const {
    const std::string_view s = trimmed(cell(row, findColumn(column)));
    for (const char* yes : {"1", "true", "yes", "on", "y"}) {
        if (equalsNoCase(s, yes)) return true;
    }
    for (const char* no : {"0", "false", "no", "off", "n"}) {
        if (equalsNoCase(s, no)) return false;
    }
    return fallback;
}

void DataTable::setString(int row, std::string_view column, std::string_view value) {
    if (row < 0 || row >= rowCount()) return;
    setCell(row, addColumn(column), value);
}

std::string DataTable::formatFloat(float value) {
    char buf[32];
    const auto [end, ec] = std::to_chars(buf, buf + sizeof buf, value);
    return ec == std::errc() ? std::string(buf, end) : std::string("0");
}

void DataTable::setFloat(int row, std::string_view column, float value) { setString(row, column, formatFloat(value)); }
void DataTable::setInt(int row, std::string_view column, int value) { setString(row, column, std::to_string(value)); }
void DataTable::setBool(int row, std::string_view column, bool value) { setString(row, column, value ? "1" : "0"); }

// ---- FileWatcher --------------------------------------------------------------------------

void FileWatcher::watch(std::filesystem::path path) {
    path_ = std::move(path);
    markSeen();
}

void FileWatcher::markSeen() {
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path_, ec);
    exists_ = !ec;
    seen_ = ec ? std::filesystem::file_time_type{} : t;
}

bool FileWatcher::changed() {
    if (path_.empty()) return false;
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(path_, ec);
    if (ec) {
        exists_ = false; // gone (or mid-save): wait for it to come back
        return false;
    }
    if (exists_ && t == seen_) return false;
    exists_ = true;
    seen_ = t;
    return true;
}

} // namespace dangine
