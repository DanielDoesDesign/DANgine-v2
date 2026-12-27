#include <dangine/rich_text.h>

#include <charconv>
#include <cstdint>
#include <format>
#include <vector>

namespace dangine {

namespace {

ImFont* g_bold = nullptr;

struct Piece {
    std::string_view text;
    ImU32 colour;
    bool bold;
};

// "{#rrggbb}" → the colour; false when it is not one.
bool hexColour(std::string_view tag, ImU32& out) {
    if (tag.size() != 7 || tag[0] != '#') return false;
    std::uint32_t rgb = 0;
    const auto [end, err] = std::from_chars(tag.data() + 1, tag.data() + 7, rgb, 16);
    if (err != std::errc() || end != tag.data() + 7) return false;
    out = IM_COL32((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255);
    return true;
}

std::vector<Piece> parse(std::string_view text) {
    std::vector<Piece> pieces;
    std::vector<ImU32> colours = {ImGui::GetColorU32(ImGuiCol_Text)};
    int bold = 0;
    std::size_t from = 0, i = 0;
    const auto flush = [&](std::size_t to) {
        if (to > from) pieces.push_back({text.substr(from, to - from), colours.back(), bold > 0});
    };
    while (i < text.size()) {
        const std::size_t close = text[i] == '{' ? text.find('}', i) : std::string_view::npos;
        if (close == std::string_view::npos) {
            ++i;
            continue;
        }
        const std::string_view tag = text.substr(i + 1, close - i - 1);
        ImU32 colour = 0;
        const bool known = tag == "b" || tag == "/b" || tag == "/" || tag == "dim" || hexColour(tag, colour);
        if (!known) {
            ++i;
            continue;
        }
        flush(i);
        if (tag == "b") ++bold;
        else if (tag == "/b") bold = bold > 0 ? bold - 1 : 0;
        else if (tag == "/") {
            if (colours.size() > 1) colours.pop_back();
        } else if (tag == "dim") colours.push_back(ImGui::GetColorU32(ImGuiCol_TextDisabled));
        else colours.push_back(colour);
        i = from = close + 1;
    }
    flush(text.size());
    return pieces;
}

} // namespace

void richText(std::string_view text) {
    const std::vector<Piece> pieces = parse(text);
    if (pieces.empty()) {
        ImGui::TextUnformatted("");
        return;
    }
    for (std::size_t n = 0; n < pieces.size(); ++n) {
        const Piece& p = pieces[n];
        if (n) ImGui::SameLine(0.0f, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, p.colour);
        const bool font = p.bold && g_bold;
        if (font) ImGui::PushFont(g_bold, 0.0f); // the current size
        ImGui::TextUnformatted(p.text.data(), p.text.data() + p.text.size());
        if (font) ImGui::PopFont();
        else if (p.bold) { // no bold font: the text again, a pixel to the right
            const ImVec2 at = ImGui::GetItemRectMin();
            ImGui::GetWindowDrawList()->AddText(ImVec2(at.x + 1.0f, at.y), p.colour, p.text.data(), p.text.data() + p.text.size());
        }
        ImGui::PopStyleColor();
    }
}

void setRichTextBold(ImFont* font) { g_bold = font; }
ImFont* richTextBold() { return g_bold; }

std::string richColour(ImU32 c) {
    return std::format("{{#{:02x}{:02x}{:02x}}}", (c >> IM_COL32_R_SHIFT) & 0xff, (c >> IM_COL32_G_SHIFT) & 0xff, (c >> IM_COL32_B_SHIFT) & 0xff);
}

} // namespace dangine
