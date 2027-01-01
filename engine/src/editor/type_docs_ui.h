#pragma once
// Documentation of types drawn from the source (source_reader.h): a struct's fields with their types,
// starting values and notes, each type explained when hovered.
#include "source_reader.h"

#include <map>
#include <string>

namespace dangine::entitytab {

// What the types in "std::vector<glm::vec3>" are, in plain words, with Godot's name for each; "" none known.
std::string explainType(const std::string& type);
// A table of its fields, or of an enum's choices. A field made of our own types opens to show theirs.
void typeFieldsTable(const TypeDoc& type, const std::map<std::string, TypeDoc>& types);
// The same as text, a line each.
std::string describeFields(const TypeDoc& type, const std::map<std::string, TypeDoc>& types, int depth = 1);

} // namespace dangine::entitytab
