#pragma once
// Reads C++ source as tokens, for the editor's documentation of the code (component_index.h): the types
// declared in it, their fields with the notes beside them, and which type a name means at a place. Not a
// compiler: it follows namespaces, aliases and using lines well enough to tell dangine::Interactable from
// squadfare::Interactable.
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace dangine {

// A field of a struct, or a choice of an enum.
struct TypeField {
    std::string name;
    std::string type;  // as written: "std::vector<cb::Hit>" ("" for an enum's choice)
    std::string start; // its starting value as written ("" none given)
    std::string note;  // the comment beside it or above it
    std::vector<std::string> types; // the types of our own code it names: keys of the documentation
};
struct TypeDoc {
    std::string name; // "Health"
    std::string full; // "dangine::combat::Health"
    std::string kind; // "struct", "enum" or "alias"
    std::string part; // who owns the file: "engine", "editor", "module combat", "squadfare", "tests"
    std::string file; // from the repository's root ("" not found in the source)
    int line = 0;
    std::string comment; // above it
    std::string code;    // as written
    std::vector<TypeField> fields;
};

namespace source {

struct Token {
    std::string_view text;
    int line = 0;
    int scope = 0; // SourceFile::scopes
};
struct Declaration {
    std::string name, full, kind;
    int file = 0, line = 0, endLine = 0;
    std::size_t first = 0, last = 0; // its body's tokens
};
struct SourceFile {
    std::string path, part;
    std::string text;               // as written
    std::vector<std::string> lines; // the same, by line
    std::string code;               // comments, strings and preprocessor lines blanked, at the same places as in text; the tokens point into it
    std::vector<Token> tokens;
    std::vector<std::string> scopes{""}; // "dangine::combat"
    std::map<std::string, std::string, std::less<>> aliases; // cb -> dangine::combat
    std::vector<std::string> usingNamespaces;
    std::map<std::string, std::string, std::less<>> usingNames; // ScreenSprite -> dangine::pixelcam::ScreenSprite
};

bool isWord(char c);
std::string trimmed(const std::string& s);
bool isEnginePart(const std::string& part); // the engine, its editor and its modules

// The source under engine/, game/ and tests/, and the types it declares.
class Code {
public:
    explicit Code(const std::filesystem::path& root);
    Code(const Code&) = delete; // the tokens point into the files
    Code& operator=(const Code&) = delete;

    const std::vector<SourceFile>& files() const { return files_; }
    int declarationCount() const { return static_cast<int>(declarations_.size()); }
    const Declaration& declaration(int i) const { return declarations_[static_cast<std::size_t>(i)]; }
    bool declares(std::string_view shortName) const { return byShort_.contains(std::string(shortName)); }
    // The type a name means at a token of a file, or -1: something else, or (`sure` false) more than one could be
    // meant. Only what the file can see counts: another game's types, or another .cpp's own, never.
    int find(int file, int scope, std::string qualifier, const std::string& name, bool& sure) const;
    // The type of this full name that `part`'s program has (the engine's, or that game's own), or -1.
    int findInProgram(const std::string& full, const std::string& part) const;
    // Tells apart types of the same full name in different programs (a game's, a test file's).
    std::string key(int declaration) const;
    TypeDoc document(int declaration) const;

private:
    bool canSee(int file, int declaration) const;
    int named(const std::string& full, int file) const;
    std::vector<TypeField> readFields(const Declaration& d) const;

    std::vector<SourceFile> files_;
    std::vector<Declaration> declarations_;
    std::unordered_map<std::string, std::vector<int>> byFull_, byShort_;
    std::map<std::string, std::string, std::less<>> aliases_; // any file's, for those made in a header
};

} // namespace source
} // namespace dangine
