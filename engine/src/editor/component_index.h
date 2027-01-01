#pragma once
// Every component in the code, and the files that use each (the Entity tab's list of all components).
// Two sources, so that neither can miss one alone:
//   - the program itself: each type used with a registry records itself (usedComponentTypes, scene_tree.h);
//   - the source, read as text: engine/, game/ and tests/. It finds who adds, reads or removes each, and the
//     components of a game that is not built into this program.
// Reading the source takes a second or two: call it off the main thread.
#include "source_reader.h"

#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace dangine {

// What a line does with a component.
enum class ComponentAccess { Adds, Reads, Checks, Removes, Reflects, Names };
const char* accessName(ComponentAccess a); // "adds it"

struct ComponentLine {
    int line = 0;
    ComponentAccess access = ComponentAccess::Names;
    std::string text; // the line's code
};
struct ComponentFile {
    std::string path; // from the repository's root: "engine/src/scene/body_system.cpp"
    std::string part; // who owns it: "engine", "editor", "module combat", "squadfare", "tests"
    std::vector<ComponentLine> lines;
    bool does(ComponentAccess a) const;
};

// Who puts it on an entity: what a review of leftovers asks first.
enum class ComponentOrigin {
    Game,       // this game adds it
    Engine,     // the engine adds it, and this game's code names it
    EngineOnly, // the engine adds it; this game's code never names it
    OtherGame,  // only another game (the sandbox) adds it
    Nobody,     // no code adds it
};

struct ComponentEntry : TypeDoc {
    bool inProgram = false; // used by the running program's code (else: only in code not built into it)
    ComponentOrigin origin = ComponentOrigin::Nobody;
    std::vector<ComponentFile> files; // this game's first, then the engine's, other games', tests
};

struct ComponentIndex {
    std::string game; // this game's part: "squadfare"
    std::vector<ComponentEntry> entries; // by name
    std::map<std::string, TypeDoc> types; // by TypeField::types: the types of our code the components' fields are made of
    int filesRead = 0;
    // Used in get<T>() and the like, but not recorded by the program: services and states, or a component of a module
    // not built in. Listed by ed_components, to check that nothing was missed.
    std::vector<std::string> notRecorded;
    std::vector<std::string> unclear; // "file:line Name": used, but which of two same-named structs is not certain
};

// Reads the source under `root`. `game` is this game's folder name under game/; `used` is usedComponentTypes().
ComponentIndex readComponentIndex(const std::filesystem::path& root, const std::string& game, const std::vector<std::string>& used);

} // namespace dangine
