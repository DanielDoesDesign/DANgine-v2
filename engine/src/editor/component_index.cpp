// Every component and the files that use it (component_index.h), from the source as source_reader.h reads it.
#include "component_index.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <set>

namespace dangine {

using source::Code;
using source::isEnginePart;
using source::isWord;
using source::SourceFile;
using source::Token;

const char* accessName(ComponentAccess a) {
    switch (a) {
    case ComponentAccess::Adds: return "adds it";
    case ComponentAccess::Reads: return "reads or changes it";
    case ComponentAccess::Checks: return "checks for it";
    case ComponentAccess::Removes: return "removes it";
    case ComponentAccess::Reflects: return "describes its fields";
    default: return "names it";
    }
}

bool ComponentFile::does(ComponentAccess a) const {
    return std::ranges::any_of(lines, [a](const ComponentLine& l) { return l.access == a; });
}

namespace {

struct Use {
    int declaration; // the type used (source::Code)
    int file;
    int line;
    ComponentAccess access;
};

const ComponentAccess* registryCall(std::string_view verb) {
    static const std::map<std::string_view, ComponentAccess> kCalls{
        {"add", ComponentAccess::Adds},     {"get", ComponentAccess::Reads},   {"each", ComponentAccess::Reads},
        {"has", ComponentAccess::Checks},   {"count", ComponentAccess::Checks}, {"remove", ComponentAccess::Removes},
    };
    const auto it = kCalls.find(verb);
    return it == kCalls.end() ? nullptr : &it->second;
}

// Every place the file names a struct as a type: reg.get<Health>(e), Health& h, DANGINE_REFLECT_COMPONENT(Health, ...).
void readUses(const Code& code, int fileIndex, std::vector<Use>& out, std::vector<std::string>& unclear) {
    const SourceFile& f = code.files()[static_cast<std::size_t>(fileIndex)];
    const std::vector<Token>& t = f.tokens;
    std::vector<const ComponentAccess*> inCall(t.size(), nullptr); // the names between a registry call's < and >
    for (std::size_t i = 0; i + 2 < t.size(); ++i) {
        const ComponentAccess* call = registryCall(t[i].text);
        if (!call || t[i + 1].text != "<") continue;
        std::size_t k = i + 2;
        while (k < t.size() && (isWord(t[k].text[0]) || t[k].text == "::" || t[k].text == ",")) ++k;
        if (k + 1 < t.size() && t[k].text == ">" && t[k + 1].text == "(")
            for (std::size_t j = i + 2; j < k; ++j) inCall[j] = call;
    }
    const auto at = [&](std::size_t i) { return i < t.size() ? t[i].text : std::string_view(); };
    for (std::size_t i = 1; i < t.size(); ++i) {
        if (!std::isupper(static_cast<unsigned char>(t[i].text[0])) || !code.declares(t[i].text)) continue;
        std::size_t first = i; // of cb::Health
        std::string qualifier;
        while (first >= 2 && at(first - 1) == "::" && isWord(at(first - 2)[0])) {
            qualifier = qualifier.empty() ? std::string(at(first - 2)) : std::string(at(first - 2)) + "::" + qualifier;
            first -= 2;
        }
        const std::string_view before = first > 0 ? at(first - 1) : std::string_view(), after = at(i + 1);
        if (before == "." || before == "->") continue;
        if ((before == "struct" || before == "class") && (after == "{" || after == ";" || after == ":" || after == "final")) continue;
        ComponentAccess access = ComponentAccess::Names;
        if (inCall[i]) {
            access = *inCall[i];
        } else if (first >= 2 && before == "(" && (at(first - 2) == "DANGINE_REFLECT_COMPONENT" || at(first - 2) == "DANGINE_REFLECT_LIVE")) {
            access = ComponentAccess::Reflects;
        } else if (!(before == "<" || after == "&" || after == "*" || after == ">" || after == "{" || after == "(" || after == "::" ||
                     (!after.empty() && isWord(after[0])))) {
            continue; // a value with a type's name (an enum's Team,)
        }
        bool sure = true;
        const int found = code.find(fileIndex, t[i].scope, qualifier, std::string(t[i].text), sure);
        if (!sure && inCall[i]) unclear.push_back(std::format("{}:{} {}", f.path, t[i].line, qualifier.empty() ? std::string(t[i].text) : qualifier + "::" + std::string(t[i].text)));
        if (found >= 0) out.push_back({found, fileIndex, t[i].line, access});
    }
}

ComponentOrigin originOf(const ComponentEntry& c, const std::string& game) {
    bool byGame = false, byEngine = false, byOther = false, gameNames = false;
    for (const ComponentFile& f : c.files) {
        gameNames |= f.part == game;
        if (!f.does(ComponentAccess::Adds) || f.part == "tests") continue;
        (f.part == game ? byGame : isEnginePart(f.part) ? byEngine : byOther) = true;
    }
    if (byGame) return ComponentOrigin::Game;
    if (byEngine) return gameNames ? ComponentOrigin::Engine : ComponentOrigin::EngineOnly;
    return byOther ? ComponentOrigin::OtherGame : ComponentOrigin::Nobody;
}

// A type's documentation, and that of every type of ours its fields name.
void documentType(const Code& code, const std::map<std::string, int>& byKey, const std::vector<TypeField>& fields, std::map<std::string, TypeDoc>& out) {
    for (const TypeField& f : fields)
        for (const std::string& key : f.types) {
            if (out.contains(key)) continue;
            const TypeDoc& doc = out[key] = code.document(byKey.at(key));
            documentType(code, byKey, doc.fields, out);
        }
}

} // namespace

ComponentIndex readComponentIndex(const std::filesystem::path& root, const std::string& game, const std::vector<std::string>& used) {
    ComponentIndex index;
    index.game = game;
    const Code code(root);
    index.filesRead = static_cast<int>(code.files().size());
    std::map<std::string, int> byKey;
    for (int i = 0; i < code.declarationCount(); ++i) byKey.try_emplace(code.key(i), i);
    std::vector<Use> uses;
    for (int i = 0; i < index.filesRead; ++i) readUses(code, i, uses, index.unclear);

    // The components: all the program records, and what code outside it adds.
    std::map<std::string, ComponentEntry> entries; // by Code::key
    for (const std::string& full : used) {
        const int d = code.findInProgram(full, game);
        ComponentEntry& c = entries[d >= 0 ? code.key(d) : "|" + full];
        c.inProgram = true;
        c.full = full;
        c.name = full.substr(full.rfind("::") == std::string::npos ? 0 : full.rfind("::") + 2);
    }
    std::set<std::string> others;
    for (const Use& u : uses) {
        const std::string& part = code.files()[static_cast<std::size_t>(u.file)].part;
        const std::string key = code.key(u.declaration);
        if (part == "tests" || u.access == ComponentAccess::Names || entries.contains(key)) continue;
        if (!isEnginePart(part) && part != game && u.access == ComponentAccess::Adds) entries[key];
        else if (isEnginePart(part) || part == game) others.insert(key);
    }
    for (const std::string& key : others)
        if (!entries.contains(key)) index.notRecorded.push_back(code.declaration(byKey.at(key)).full);
    for (auto& [key, c] : entries) {
        const auto it = byKey.find(key);
        if (it == byKey.end()) continue;
        static_cast<TypeDoc&>(c) = code.document(it->second);
        documentType(code, byKey, c.fields, index.types);
    }
    for (const Use& u : uses) {
        const auto it = entries.find(code.key(u.declaration));
        if (it == entries.end()) continue;
        ComponentEntry& c = it->second;
        const SourceFile& f = code.files()[static_cast<std::size_t>(u.file)];
        if (c.files.empty() || c.files.back().path != f.path) c.files.push_back({f.path, f.part, {}});
        auto& lines = c.files.back().lines;
        // A line says what it does once: naming the type as well adds nothing.
        if (u.access != ComponentAccess::Names)
            std::erase_if(lines, [&](const ComponentLine& l) { return l.line == u.line && l.access == ComponentAccess::Names; });
        const bool repeat = std::ranges::any_of(lines, [&](const ComponentLine& l) { return l.line == u.line && (l.access == u.access || u.access == ComponentAccess::Names); });
        if (!repeat) lines.push_back({u.line, u.access, source::trimmed(f.lines[static_cast<std::size_t>(u.line) - 1])});
    }
    for (auto& [key, c] : entries) {
        const auto rank = [&](const std::string& part) { return part == game ? 0 : isEnginePart(part) ? 1 : part == "tests" ? 3 : 2; };
        std::ranges::stable_sort(c.files, [&](const ComponentFile& a, const ComponentFile& b) {
            return rank(a.part) != rank(b.part) ? rank(a.part) < rank(b.part) : a.part < b.part;
        });
        c.origin = originOf(c, game);
        index.entries.push_back(std::move(c));
    }
    std::ranges::sort(index.entries, [](const ComponentEntry& a, const ComponentEntry& b) { return a.name != b.name ? a.name < b.name : a.full < b.full; });
    return index;
}

} // namespace dangine
