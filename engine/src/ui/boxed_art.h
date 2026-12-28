#pragma once
// LimboConsole's boxed letters: `text` as two rows of block characters (UTF-8: █ ▀ ▄ ░ ▒), for the
// console's greeting. Letters it has no glyph for become a checker.
#include <array>
#include <string>
#include <string_view>

namespace dangine {

std::array<std::string, 2> boxedArt(std::string_view text);

} // namespace dangine
