#include <dangine/ui/theme.h>

#include <algorithm>

namespace dangine::ui {
namespace {
std::vector<Theme>& themes() {
    static std::vector<Theme> t;
    return t;
}
} // namespace

void registerTheme(Theme theme) {
    auto& all = themes();
    const auto it = std::find_if(all.begin(), all.end(), [&](const Theme& t) { return t.name == theme.name; });
    if (it != all.end()) *it = std::move(theme);
    else all.push_back(std::move(theme));
}

const Theme* findTheme(const std::string& name) {
    for (const Theme& t : themes())
        if (t.name == name) return &t;
    return nullptr;
}

std::vector<std::string> themeNames() {
    std::vector<std::string> out;
    for (const Theme& t : themes()) out.push_back(t.name);
    return out;
}

} // namespace dangine::ui
