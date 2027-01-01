#include "open_source.h"

#include <dangine/files.h>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_misc.h>

#include <format>
#include <fstream>

namespace dangine {

std::filesystem::path sourceRoot() { return sourceAssets().parent_path().parent_path().parent_path(); }

int lineStartingWith(const std::string& path, const std::string& text) {
    std::ifstream in(sourceRoot() / path);
    std::string line;
    for (int n = 1; std::getline(in, line); ++n)
        if (line.starts_with(text)) return n;
    return 0;
}

bool openInVsCode(const std::string& path, int line, std::string& error) {
    const std::filesystem::path file = sourceRoot() / path;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return error = "No such file: " + file.generic_string(), false;
    std::string url = "vscode://file/";
    for (const char c : file.generic_string()) {
        if (c == ' ' || c == '%' || c == '#' || c == '?') url += std::format("%{:02X}", static_cast<unsigned>(c));
        else url += c;
    }
    if (line > 0) url += std::format(":{}", line);
    if (!SDL_OpenURL(url.c_str())) return error = std::string("VS Code did not open: ") + SDL_GetError(), false;
    return true;
}

} // namespace dangine
