// The UI preview hook (ui_preview.h).
#include <dangine/ui_preview.h>

#include <optional>

namespace dangine {

namespace {
std::optional<UiPreview>& slot() {
    static std::optional<UiPreview> s;
    return s;
}
} // namespace

void setUiPreview(UiPreview preview) { slot() = std::move(preview); }

const UiPreview* uiPreview() { return slot() ? &*slot() : nullptr; }

} // namespace dangine
