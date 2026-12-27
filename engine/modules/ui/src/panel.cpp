#include <dangine/ui/panel.h>

#include <utility>

namespace dangine::ui {

Widget column(std::vector<Widget> children, std::string id) {
    Widget w{.kind = Kind::Column, .id = std::move(id)};
    w.children = std::move(children);
    return w;
}

Widget row(std::vector<Widget> children, std::string id) {
    Widget w{.kind = Kind::Row, .id = std::move(id)};
    w.children = std::move(children);
    return w;
}

Widget label(std::string text, std::string style) { return {.kind = Kind::Label, .text = std::move(text), .style = std::move(style)}; }

Widget button(std::string id, std::string text) { return {.kind = Kind::Button, .id = std::move(id), .text = std::move(text)}; }

Widget toggle(std::string id, std::string text, bool on) {
    return {.kind = Kind::Toggle, .id = std::move(id), .text = std::move(text), .on = on};
}

Widget selector(std::string id, std::string text, std::vector<std::string> options, int index) {
    Widget w{.kind = Kind::Selector, .id = std::move(id), .text = std::move(text)};
    w.options = std::move(options);
    w.index = index;
    return w;
}

Widget slider(std::string id, std::string text, float value, float min, float max) {
    return {.kind = Kind::Slider, .id = std::move(id), .text = std::move(text), .value = value, .min = min, .max = max};
}

Widget* find(Widget& root, std::string_view id) {
    if (root.id == id) return &root;
    for (Widget& c : root.children)
        if (Widget* w = find(c, id)) return w;
    return nullptr;
}

const Widget* find(const Widget& root, std::string_view id) { return find(const_cast<Widget&>(root), id); }

bool interactive(const Widget& w) {
    return w.enabled && (w.kind == Kind::Button || w.kind == Kind::Toggle || w.kind == Kind::Selector || w.kind == Kind::Slider);
}

} // namespace dangine::ui
