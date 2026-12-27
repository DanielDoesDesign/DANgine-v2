#pragma once
// Rich text for ImGui: one line with colour and weight tags inside it.
//   "{b}bold{/b}  {#ff8800}orange{/}  {dim}grey{/}  {b}{#66c2ff}both{/}{/b}"
// Colours nest ({/} goes back to the one before). A brace that is not a tag prints as it is.
// Debug-build tooling, like the rest of the ImGui windows.
#include <imgui.h>

#include <string>
#include <string_view>

namespace dangine {

// Draws the line (ImGui::TextUnformatted pieces, one item per piece).
void richText(std::string_view text);
// The font {b} uses (the editor's Look page sets it); none: drawn twice a pixel apart.
void setRichTextBold(ImFont* font);
ImFont* richTextBold();
// "{#rrggbb}": the tag for a colour.
std::string richColour(ImU32 colour);

} // namespace dangine
