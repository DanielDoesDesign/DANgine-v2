// LimboConsole's boxed letters (addons/limbo_console/ascii_art.gd, MIT, (c) 2024 Serhii Snitsaruk):
// two rows of block characters per letter, for the console's greeting (console_view.cpp).
// Generated from the Squadfare reference copy; edit the table, not the generator.
#include "ui/boxed_art.h"

namespace dangine {

namespace {
struct Glyph {
    char c;
    const char* top;
    const char* bottom;
};
const Glyph kGlyphs[] = {
    {'a', "▒▄▀█", "░█▀█"},
    {'b', "░█▄▄", "▒█▄█"},
    {'c', "░▄▀▀", "░▀▄▄"},
    {'d', "▒█▀▄", "░█▄▀"},
    {'e', "░██▀", "▒█▄▄"},
    {'f', "░█▀▀", "░█▀░"},
    {'g', "▒▄▀▀", "░▀▄█"},
    {'h', "░█▄█", "▒█▒█"},
    {'i', "░█", "░█"},
    {'j', "░░▒█", "░▀▄█"},
    {'k', "░█▄▀", "░█▒█"},
    {'l', "░█▒░", "▒█▄▄"},
    {'m', "▒█▀▄▀█", "░█▒▀▒█"},
    {'n', "░█▄░█", "░█▒▀█"},
    {'o', "░█▀█", "▒█▄█"},
    {'p', "▒█▀█", "░█▀▀"},
    {'q', "░▄▀▄", "░▀▄█"},
    {'r', "▒█▀█", "░█▀▄"},
    {'s', "░▄▀", "▒▄█"},
    {'t', "░▀█▀", "░▒█▒"},
    {'u', "░█░█", "▒█▄█"},
    {'v', "░█░█", "▒▀▄▀"},
    {'w', "▒█░█░█", "░▀▄▀▄▀"},
    {'x', "░▀▄▀", "░█▒█"},
    {'y', "░▀▄▀", "░▒█▒"},
    {'z', "░▀█", "▒█▄"},
    {' ', "░", "░"},
    {'_', "░░░", "▒▄▄"},
    {',', "░▒", "░█"},
    {'.', "░░", "░▄"},
    {'!', "░█", "░▄"},
    {'-', "░▒░", "░▀▀"},
    {'?', "░▀▀▄", "░▒█▀"},
    {':', "░▄░", "▒▄▒"},
    {'0', "░▄▀▄", "░▀▄▀"},
    {'1', "░▄█", "░░█"},
    {'2', "░▀█", "░█▄"},
    {'3', "░▀██", "░▄▄█"},
    {'4', "░█▄", "░░█"},
    {'5', "░█▀", "░▄█"},
    {'6', "░█▀", "░██"},
    {'7', "░▀█", "░█░"},
    {'8', "░█▄█", "░█▄█"},
    {'9', "░██", "░▄█"},
};
const Glyph kUnsupported{'?', "░▒░", "▒░▒"};
} // namespace

std::array<std::string, 2> boxedArt(std::string_view text) {
    std::array<std::string, 2> rows;
    for (char ch : text) {
        const char c = ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        const Glyph* g = &kUnsupported;
        for (const Glyph& k : kGlyphs)
            if (k.c == c) g = &k;
        rows[0] += g->top, rows[1] += g->bottom;
    }
    return rows;
}

} // namespace dangine
