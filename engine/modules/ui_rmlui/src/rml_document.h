#pragma once
// A panel model as an RML document (RmlUi's HTML), with a style sheet made from the theme. Each
// interactive widget gets the element id "w<N>" (N its index in `refs`); a selector's arrows are
// "w<N>-prev" and "w<N>-next".
#include <dangine/ui/panel.h>
#include <dangine/ui/theme.h>

#include <string>
#include <vector>

namespace dangine::ui_rmlui {

std::string rmlDocument(const ui::Panel& panel, const ui::Theme& theme, std::vector<const ui::Widget*>& refs);

} // namespace dangine::ui_rmlui
