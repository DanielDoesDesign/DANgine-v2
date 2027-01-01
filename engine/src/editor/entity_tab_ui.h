#pragma once
// What the Entity tab's files share (entity_tab.cpp, component_catalogue.cpp).
#include <imgui.h>

#include <string>

namespace dangine::entitytab {

// A wrapped tooltip for the last item.
void tooltip(const std::string& text, ImGuiHoveredFlags also = 0);
// A (?) after the last item, explaining an idea.
void helpMark(const char* text);
// What a component does in a plain sentence (setComponentHelp), by its short name; "" none written.
std::string componentHelp(const std::string& name);

// Why a kind's edits on a bench cannot be kept ("": they can), as the game says (BenchPrefabs::noKeep).
std::string whyNotKept(const std::string& kind);

} // namespace dangine::entitytab
