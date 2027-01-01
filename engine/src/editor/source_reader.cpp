// Reads the source as tokens (source_reader.h).
#include "source_reader.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

namespace dangine::source {

namespace fs = std::filesystem;

bool isWord(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

std::string trimmed(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool isEnginePart(const std::string& part) { return part == "engine" || part == "editor" || part.starts_with("module "); }

namespace {

// "engine/modules/combat/..." -> "module combat"
std::string partOf(const std::string& path) {
    const auto folder = [&](std::string_view before) {
        const std::size_t from = before.size();
        return path.substr(from, path.find('/', from) - from);
    };
    if (path.starts_with("engine/modules/")) return "module " + folder("engine/modules/");
    if (path.starts_with("game/")) return folder("game/");
    if (path.starts_with("tests/")) return "tests";
    if (path.starts_with("engine/src/editor/") || path.starts_with("engine/include/dangine/editor/")) return "editor";
    return "engine";
}

// Comments, strings, characters and preprocessor lines as spaces; line breaks kept.
std::string blankNonCode(const std::string& s) {
    std::string out = s;
    const std::size_t n = s.size();
    const auto blank = [&](std::size_t from, std::size_t to) {
        for (std::size_t k = from; k < std::min(to, n); ++k)
            if (s[k] != '\n') out[k] = ' ';
    };
    bool lineStart = true;
    for (std::size_t i = 0; i < n;) {
        const char c = s[i];
        std::size_t end = i;
        if (c == '/' && i + 1 < n && s[i + 1] == '/') {
            end = std::min(s.find('\n', i), n);
        } else if (c == '/' && i + 1 < n && s[i + 1] == '*') {
            const std::size_t close = s.find("*/", i + 2);
            end = close == std::string::npos ? n : close + 2;
        } else if (c == '#' && lineStart) {
            end = i;
            do end = std::min(s.find('\n', end + 1), n);
            while (end < n && (s[end - 1] == '\\' || (s[end - 1] == '\r' && s[end - 2] == '\\')));
        } else if (c == '"' && i > 0 && s[i - 1] == 'R') {
            const std::size_t open = std::min(s.find('(', i), n);
            const std::size_t close = s.find(")" + s.substr(i + 1, open - i - 1) + "\"", open);
            end = close == std::string::npos ? n : close + (open - i - 1) + 2;
        } else if (c == '"' || (c == '\'' && !(i > 0 && isWord(s[i - 1])))) { // 1'000 is a number
            end = i + 1;
            while (end < n && s[end] != c && s[end] != '\n') end += s[end] == '\\' ? 2 : 1;
            end = std::min(end + 1, n);
        }
        if (end > i) {
            blank(i, end);
            i = end;
            continue;
        }
        if (c == '\n') lineStart = true;
        else if (!std::isspace(static_cast<unsigned char>(c))) lineStart = false;
        ++i;
    }
    return out;
}

void splitTokens(SourceFile& f) {
    const std::string_view s = f.code;
    int line = 1;
    for (std::size_t i = 0; i < s.size();) {
        if (s[i] == '\n') ++line;
        if (std::isspace(static_cast<unsigned char>(s[i]))) {
            ++i;
            continue;
        }
        std::size_t len = 1;
        if (isWord(s[i])) {
            while (i + len < s.size() && isWord(s[i + len])) ++len;
        } else if (s.substr(i, 2) == "::" || s.substr(i, 2) == "->") {
            len = 2;
        }
        f.tokens.push_back({s.substr(i, len), line});
        i += len;
    }
}

std::string join(const std::string& scope, const std::string& name) { return scope.empty() ? name : scope + "::" + name; }

// a::b::c from token i on; i ends past it.
std::string readPath(const std::vector<Token>& t, std::size_t& i) {
    std::string path;
    if (i < t.size() && t[i].text == "::") ++i;
    while (i < t.size() && isWord(t[i].text[0])) {
        path += t[i++].text;
        if (i + 1 >= t.size() || t[i].text != "::" || !isWord(t[i + 1].text[0])) break;
        path += "::", ++i;
    }
    return path;
}

// The scope of every token; the file's types, aliases and using lines.
void readScopes(SourceFile& f, int fileIndex, std::vector<Declaration>& out) {
    struct Open {
        int scope;
        int declaration; // in `out`, or -1
    };
    std::vector<Open> open;
    int scope = 0;
    std::vector<Token>& t = f.tokens;
    const auto enter = [&](const std::string& path) {
        f.scopes.push_back(join(f.scopes[static_cast<std::size_t>(scope)], path));
        return static_cast<int>(f.scopes.size()) - 1;
    };
    const auto mark = [&](std::size_t from, std::size_t to) {
        for (std::size_t k = from; k < std::min(to, t.size()); ++k) t[k].scope = scope;
    };
    for (std::size_t i = 0; i < t.size();) {
        t[i].scope = scope;
        const std::string_view w = t[i].text;
        if (w == "{") {
            open.push_back({scope, -1});
        } else if (w == "}") {
            if (!open.empty()) {
                if (open.back().declaration >= 0) {
                    Declaration& d = out[static_cast<std::size_t>(open.back().declaration)];
                    d.endLine = t[i].line, d.last = i;
                }
                scope = open.back().scope;
                open.pop_back();
            }
        } else if (w == "using" || w == "namespace") {
            std::size_t k = i + 1;
            const bool directive = w == "using" && k < t.size() && t[k].text == "namespace";
            if (directive) ++k;
            const std::string path = readPath(t, k);
            const std::string_view next = k < t.size() ? t[k].text : std::string_view();
            if (directive) {
                f.usingNamespaces.push_back(path);
            } else if (w == "namespace" && next == "=") {
                f.aliases[path] = readPath(t, ++k);
            } else if (w == "using" && next == ";" && path.find("::") != std::string::npos) {
                f.usingNames[path.substr(path.rfind("::") + 2)] = path;
            } else if (w == "using" && next == "=" && std::isupper(static_cast<unsigned char>(path[0]))) { // using MeshHandle = ...;
                std::size_t end = k;
                while (end < t.size() && t[end].text != ";") ++end;
                out.push_back({path, join(f.scopes[static_cast<std::size_t>(scope)], path), "alias", fileIndex, t[i].line, t[std::min(end, t.size() - 1)].line, k, end});
            } else if (w == "namespace" && next == "{") {
                mark(i, k + 1);
                open.push_back({scope, -1});
                if (!path.empty()) scope = enter(path); // an unnamed one adds nothing to the names
                i = k + 1;
                continue;
            }
        } else if ((w == "struct" || w == "class" || w == "enum") && i + 3 < t.size()) {
            const bool choices = w == "enum";
            const std::size_t at = choices && (t[i + 1].text == "class" || t[i + 1].text == "struct") ? i + 2 : i + 1; // its name
            std::size_t k = at + 1;
            if (t[k].text == "final") ++k;
            if (k < t.size() && t[k].text == ":")
                while (k < t.size() && t[k].text != "{" && t[k].text != ";") ++k;
            if (k < t.size() && t[k].text == "{" && isWord(t[at].text[0])) {
                const std::string name(t[at].text);
                out.push_back({name, join(f.scopes[static_cast<std::size_t>(scope)], name), choices ? "enum" : "struct", fileIndex, t[i].line, t[i].line, k + 1, k + 1});
                mark(i, k + 1);
                open.push_back({scope, static_cast<int>(out.size()) - 1});
                scope = enter(name);
                i = k + 1;
                continue;
            }
        }
        ++i;
    }
}

std::vector<SourceFile> readFiles(const fs::path& root) {
    std::vector<SourceFile> files;
    const std::size_t cut = root.generic_string().size() + 1;
    for (const char* top : {"engine", "game", "tests"}) {
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root / top, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string ext = it->path().extension().string();
            if (it->is_directory() && it->path().filename() == "build") it.disable_recursion_pending();
            if (ext != ".h" && ext != ".cpp") continue;
            std::ifstream in(it->path(), std::ios::binary);
            SourceFile& f = files.emplace_back();
            f.text.assign(std::istreambuf_iterator<char>(in), {});
            const std::string& text = f.text;
            f.path = it->path().generic_string().substr(cut);
            f.part = partOf(f.path);
            for (std::size_t a = 0; a < text.size();) {
                const std::size_t b = std::min(text.find('\n', a), text.size());
                f.lines.push_back(text.substr(a, b - a - (b > a && text[b - 1] == '\r' ? 1 : 0)));
                a = b + 1;
            }
            f.code = blankNonCode(text);
        }
    }
    return files;
}

// "// the note" -> "the note"
std::string commentText(const std::string& line) {
    const std::string text = trimmed(line);
    const std::size_t from = text.find_first_not_of("/!< ");
    return from == std::string::npos ? "" : text.substr(from);
}
bool isCommentLine(const std::string& line) { return trimmed(line).starts_with("//"); }

void addText(std::string& to, const std::string& more) {
    if (!more.empty()) to += (to.empty() ? "" : " ") + more;
}

// Where the line's comment starts, or npos (one in a string does not count: it was blanked with its string).
std::size_t commentColumn(const SourceFile& f, int line) {
    const std::string& text = f.lines[static_cast<std::size_t>(line) - 1];
    for (std::size_t at = text.find("//"); at != std::string::npos; at = text.find("//", at + 2))
        if (std::ranges::count(text.substr(0, at), '"') % 2 == 0) return at;
    return std::string::npos;
}

// The comment beside a declaration that ends on line `last`, with the lines that carry it on beneath.
std::string noteBeside(const SourceFile& f, int last) {
    std::string note;
    if (const std::size_t at = commentColumn(f, last); at != std::string::npos) {
        addText(note, commentText(f.lines[static_cast<std::size_t>(last) - 1].substr(at)));
        for (int l = last + 1; l <= static_cast<int>(f.lines.size()) && isCommentLine(f.lines[static_cast<std::size_t>(l) - 1]) && commentColumn(f, l) == at; ++l)
            addText(note, commentText(f.lines[static_cast<std::size_t>(l) - 1]));
    }
    return note;
}
std::string noteAbove(const SourceFile& f, int line) {
    int top = line - 1;
    while (top > 0 && isCommentLine(f.lines[static_cast<std::size_t>(top) - 1])) --top;
    if (top > 0 && top < line - 1) { // not the end of the note beside the field before
        const std::size_t beside = commentColumn(f, top);
        while (top + 1 < line && beside != std::string::npos && commentColumn(f, top + 1) == beside) ++top;
    }
    std::string note;
    for (int l = top + 1; l < line; ++l) addText(note, commentText(f.lines[static_cast<std::size_t>(l) - 1]));
    return note;
}

} // namespace

Code::Code(const fs::path& root) : files_(readFiles(root)) {
    for (std::size_t i = 0; i < files_.size(); ++i) { // files_ no longer grows: the tokens point into each one's code
        splitTokens(files_[i]);
        readScopes(files_[i], static_cast<int>(i), declarations_);
        for (const auto& [from, to] : files_[i].aliases) aliases_.try_emplace(from, to);
    }
    for (std::size_t i = 0; i < declarations_.size(); ++i) {
        byFull_[declarations_[i].full].push_back(static_cast<int>(i));
        byShort_[declarations_[i].name].push_back(static_cast<int>(i));
    }
}

bool Code::canSee(int file, int declaration) const {
    const Declaration& d = this->declaration(declaration);
    if (d.file == file) return true;
    const SourceFile& in = files_[static_cast<std::size_t>(d.file)];
    const std::string& from = files_[static_cast<std::size_t>(file)].part;
    return in.path.ends_with(".h") && (isEnginePart(in.part) || in.part == from || from == "tests");
}

int Code::named(const std::string& full, int file) const {
    const auto it = byFull_.find(full);
    if (it == byFull_.end()) return -1;
    int found = -1;
    for (const int d : it->second) {
        if (!canSee(file, d)) continue;
        if (declaration(d).file == file) return d; // its own before a header's
        if (found < 0) found = d;
    }
    return found;
}

int Code::findInProgram(const std::string& full, const std::string& part) const {
    const auto it = byFull_.find(full);
    if (it == byFull_.end()) return -1;
    for (const int d : it->second)
        if (const std::string& p = files_[static_cast<std::size_t>(declaration(d).file)].part; p == part || isEnginePart(p)) return d;
    return -1;
}

int Code::find(int file, int scope, std::string qualifier, const std::string& name, bool& sure) const {
    const SourceFile& f = files_[static_cast<std::size_t>(file)];
    sure = true;
    if (!qualifier.empty()) {
        const std::string first = qualifier.substr(0, qualifier.find("::"));
        const auto own = f.aliases.find(first);
        const auto shared = aliases_.find(first);
        if (own != f.aliases.end()) qualifier = own->second + qualifier.substr(first.size());
        else if (shared != aliases_.end()) qualifier = shared->second + qualifier.substr(first.size());
    }
    const std::string wanted = join(qualifier, name);
    for (std::string s = f.scopes[static_cast<std::size_t>(scope)];;) {
        if (const int d = named(join(s, wanted), file); d >= 0) return d;
        if (s.empty()) break;
        const std::size_t cut = s.rfind("::");
        s = cut == std::string::npos ? "" : s.substr(0, cut);
    }
    if (qualifier.empty())
        if (const auto it = f.usingNames.find(name); it != f.usingNames.end())
            if (const int d = named(it->second, file); d >= 0) return d;
    for (const std::string& ns : f.usingNamespaces)
        for (const std::string& full : {join(ns, wanted), join("dangine::" + ns, wanted)})
            if (const int d = named(full, file); d >= 0) return d;
    // Not reached by the rules above (a function defined as squadfare::f, a using in a header): the only one it can be.
    int only = -1;
    if (const auto it = byShort_.find(name); it != byShort_.end())
        for (const int d : it->second) {
            if (!canSee(file, d) || (!qualifier.empty() && !declaration(d).full.ends_with("::" + wanted))) continue;
            if (only >= 0 && declaration(only).full != declaration(d).full) return sure = false, -1;
            only = d;
        }
    return only;
}

std::string Code::key(int i) const {
    const Declaration& d = declaration(i);
    const SourceFile& f = files_[static_cast<std::size_t>(d.file)];
    return (isEnginePart(f.part) ? "" : f.part == "tests" ? f.path : f.part) + "|" + d.full;
}

// The fields of a struct (its functions, types and constants left out), or the choices of an enum.
std::vector<TypeField> Code::readFields(const Declaration& d) const {
    std::vector<TypeField> out;
    if (d.kind == "alias") return out;
    const SourceFile& f = files_[static_cast<std::size_t>(d.file)];
    const std::vector<Token>& t = f.tokens;
    const auto written = [&](std::size_t from, std::size_t to) { // the text of tokens from..to-1, on one line
        if (from >= to) return std::string();
        const auto offset = [&](std::size_t k) { return static_cast<std::size_t>(t[k].text.data() - f.code.data()); };
        std::string text;
        // To the next token, so a string (blanked in the code) at the end is in it; its comments are not.
        for (std::size_t k = offset(from), end = offset(to); k < end; ++k) {
            if (f.text[k] == '/' && k + 1 < end && f.text[k + 1] == '/' && (k == 0 || f.text[k - 1] != ':')) {
                while (k < end && f.text[k] != '\n') ++k;
                continue;
            }
            const char c = std::isspace(static_cast<unsigned char>(f.text[k])) ? ' ' : f.text[k];
            if (c != ' ' || (!text.empty() && text.back() != ' ')) text += c;
        }
        return trimmed(text);
    };
    const auto note = [&](TypeField& field, int first, int last) {
        if (first == d.line) return; // all on one line: the comment is the type's own
        field.note = noteBeside(f, last);
        if (field.note.empty()) field.note = noteAbove(f, first);
    };
    // Past the bracket that closes the one at k.
    const auto skip = [&](std::size_t k) {
        int depth = 0;
        for (; k < d.last; ++k) {
            const std::string_view w = t[k].text;
            if (w == "{" || w == "(" || w == "[") ++depth;
            if ((w == "}" || w == ")" || w == "]") && --depth == 0) return k + 1;
        }
        return d.last;
    };
    if (d.kind == "enum") {
        for (std::size_t i = d.first; i < d.last;) {
            std::size_t end = i;
            while (end < d.last && t[end].text != ",") end = t[end].text == "(" || t[end].text == "{" ? skip(end) : end + 1;
            TypeField& field = out.emplace_back();
            field.name = t[i].text;
            if (i + 1 < end && t[i + 1].text == "=") field.start = written(i + 2, end);
            note(field, t[i].line, t[std::min(end, d.last - 1)].line);
            i = end + 1;
        }
        return out;
    }
    for (std::size_t i = d.first; i < d.last;) {
        const std::string_view w = t[i].text;
        if (w == ";") {
            ++i;
            continue;
        }
        if ((w == "public" || w == "private" || w == "protected") && i + 1 < d.last && t[i + 1].text == ":") {
            i += 2;
            continue;
        }
        // One declaration: where its type and first name end, and whether it is a function.
        std::size_t k = i, valueAt = 0;
        int angles = 0;
        bool function = false;
        for (; k < d.last && t[k].text != ";"; ) {
            const std::string_view x = t[k].text;
            if (!valueAt && x == "<") ++angles;
            if (!valueAt && x == ">") --angles;
            if (!valueAt && angles == 0 && (x == "=" || x == "{" || x == "[" || x == ",")) valueAt = k;
            if (!valueAt && angles == 0 && x == "(") function = true, valueAt = k;
            if (x == "{" || x == "(" || x == "[") {
                const std::size_t after = skip(k);
                if (function && x == "{" && (after >= d.last || (t[after].text != "," && t[after].text != "{"))) { // its body (not a member's {} start)
                    k = after;
                    break;
                }
                k = after;
                continue;
            }
            ++k;
        }
        const std::size_t end = k;
        if (!valueAt) valueAt = end;
        const bool type = w == "struct" || w == "class" || w == "enum" || w == "using" || w == "friend" || w == "template" || w == "static" || w == "typedef" || w == "constexpr";
        bool isOperator = false;
        for (std::size_t j = i; j < valueAt; ++j) isOperator |= t[j].text == "operator";
        if (!function && !type && !isOperator && valueAt >= i + 2 && isWord(t[valueAt - 1].text[0])) {
            const std::size_t nameAt = valueAt - 1;
            TypeField shared;
            shared.type = written(i, nameAt);
            for (std::size_t j = i; j < nameAt; ++j) {
                if (!std::isupper(static_cast<unsigned char>(t[j].text[0])) || !declares(t[j].text)) continue;
                std::string qualifier;
                for (std::size_t q = j; q >= i + 2 && t[q - 1].text == "::"; q -= 2) qualifier = std::string(t[q - 2].text) + (qualifier.empty() ? "" : "::") + qualifier;
                bool sure = true;
                if (const int found = find(d.file, t[j].scope, qualifier, std::string(t[j].text), sure); found >= 0)
                    if (const std::string key = this->key(found); std::ranges::find(shared.types, key) == shared.types.end()) shared.types.push_back(key);
            }
            note(shared, t[i].line, t[std::min(end, d.last - 1)].line);
            for (std::size_t j = nameAt; j < end;) { // float min = 0, max = 1;
                TypeField field = shared;
                field.name = t[j].text;
                std::size_t stop = j + 1;
                while (stop < end && t[stop].text != ",") stop = t[stop].text == "{" || t[stop].text == "(" || t[stop].text == "[" ? skip(stop) : stop + 1;
                std::size_t from = j + 1;
                if (from < stop && t[from].text == "[") { // an array's size belongs to its type
                    const std::size_t sized = skip(from);
                    field.type += written(from, sized);
                    from = sized;
                }
                if (from < stop && t[from].text == "=") ++from;
                field.start = written(from, stop);
                out.push_back(std::move(field));
                j = stop + 1;
            }
        }
        i = end + (end < d.last && t[end].text == ";" ? 1 : 0);
    }
    return out;
}

TypeDoc Code::document(int i) const {
    const Declaration& d = declaration(i);
    const SourceFile& f = files_[static_cast<std::size_t>(d.file)];
    TypeDoc doc{d.name, d.full, d.kind, f.part, f.path, d.line, {}, {}, {}};
    for (int l = d.line; l <= d.endLine && l <= static_cast<int>(f.lines.size()); ++l) doc.code += f.lines[static_cast<std::size_t>(l) - 1] + "\n";
    doc.comment = noteAbove(f, d.line);
    if (doc.comment.empty() && d.line == d.endLine) doc.comment = noteBeside(f, d.line);
    doc.fields = readFields(d);
    return doc;
}

} // namespace dangine::source
