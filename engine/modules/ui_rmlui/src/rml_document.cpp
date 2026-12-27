#include "rml_document.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace dangine::ui_rmlui {
namespace {

std::string colour(const glm::vec4& c) {
    const auto b = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
    return std::format("rgba({},{},{},{})", b(c.r), b(c.g), b(c.b), b(c.a));
}

std::string escaped(const std::string& s) {
    std::string out;
    for (const char c : s) {
        if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

// The body's flex alignment for an anchor: justify (main axis, vertical) and align (cross, horizontal).
std::pair<const char*, const char*> placement(ui::Anchor a) {
    switch (a) {
    case ui::Anchor::Centre: return {"center", "center"};
    case ui::Anchor::Top: return {"flex-start", "center"};
    case ui::Anchor::Bottom: return {"flex-end", "center"};
    case ui::Anchor::Left: return {"center", "flex-start"};
    case ui::Anchor::Right: return {"center", "flex-end"};
    case ui::Anchor::TopLeft: return {"flex-start", "flex-start"};
    case ui::Anchor::TopRight: return {"flex-start", "flex-end"};
    case ui::Anchor::BottomLeft: return {"flex-end", "flex-start"};
    case ui::Anchor::BottomRight: return {"flex-end", "flex-end"};
    }
    return {"center", "center"};
}

std::string styleSheet(const ui::Panel& panel, const ui::Theme& t) {
    const auto [justify, align] = placement(panel.anchor);
    const float half = t.spacing * 0.5f;
    std::string s;
    s += std::format("body {{ width: 100%; height: 100%; display: flex; flex-direction: column; justify-content: {}; align-items: {}; "
                     "font-family: {}; font-size: {}px; color: {}; background-color: {}; }}\n",
                     justify, align, t.fontFamily, t.fontSize, colour(t.text), panel.dimBelow ? colour(t.dim) : "transparent");
    s += "div, p { display: block; }\n";
    s += std::format(".panel {{ display: flex; flex-direction: column; align-items: center; margin: {}px; padding: {}px; {} }}\n",
                     t.padding * 2.0f, panel.frame ? t.padding : 0.0f,
                     panel.frame ? std::format("background-color: {}; border: {}px {}; border-radius: {}px;", colour(t.panel), t.borderWidth, colour(t.border), t.radius)
                                 : std::string());
    s += std::format(".col {{ display: flex; flex-direction: column; align-items: center; }}\n"
                     ".row {{ display: flex; flex-direction: row; align-items: center; justify-content: center; }}\n"
                     ".col > * {{ margin: {0}px 0px; }} .row > * {{ margin: 0px {0}px; }}\n",
                     half);
    s += std::format(".title {{ font-size: {}px; color: {}; }} .small {{ font-size: {}px; }} .disabled {{ color: {}; }}\n", t.titleSize,
                     colour(t.title), t.smallSize, colour(t.textDisabled));
    s += std::format(".btn {{ min-width: {}px; height: {}px; line-height: {}px; padding: 0px {}px; text-align: center; background-color: {}; "
                     "color: {}; border: {}px {}; border-radius: {}px; tab-index: auto; focus: auto; nav: vertical; }}\n",
                     t.buttonWidth, t.buttonHeight, t.buttonHeight, t.padding, colour(t.button), colour(t.buttonText), t.borderWidth,
                     colour(t.border), t.radius);
    s += std::format(".btn:hover {{ background-color: {}; }} .btn:focus {{ background-color: {}; border-color: {}; }}\n", colour(t.buttonHover),
                     colour(t.buttonHover), colour(t.focus));
    s += std::format(".arrow {{ min-width: {0}px; width: {0}px; padding: 0px; }}\n", t.buttonHeight);
    s += std::format(".toggle {{ tab-index: auto; focus: auto; nav: vertical; height: {}px; line-height: {}px; }} .toggle:focus {{ color: {}; }}\n",
                     t.buttonHeight, t.buttonHeight, colour(t.focus));
    s += std::format("input.range {{ width: 100px; height: {}px; tab-index: auto; nav: vertical; }} "
                     "input.range slidertrack {{ background-color: {}; height: 2px; margin-top: {}px; }} "
                     "input.range sliderbar {{ width: 6px; background-color: {}; }} input.range:focus sliderbar {{ background-color: {}; }}\n",
                     t.buttonHeight * 0.7f, colour(t.border), t.buttonHeight * 0.35f - 1.0f, colour(t.text), colour(t.focus));
    return s;
}

void widget(const ui::Widget& w, std::string& out, std::vector<const ui::Widget*>& refs) {
    const auto ref = [&] {
        refs.push_back(&w);
        return std::format("w{}", refs.size() - 1);
    };
    const std::string off = w.enabled ? "" : " disabled";
    switch (w.kind) {
    case ui::Kind::Column:
    case ui::Kind::Row:
        out += w.kind == ui::Kind::Column ? "<div class=\"col\">" : "<div class=\"row\">";
        for (const ui::Widget& c : w.children) widget(c, out, refs);
        out += "</div>";
        break;
    case ui::Kind::Label: out += std::format("<p class=\"{}{}\">{}</p>", w.style, off, escaped(w.text)); break;
    case ui::Kind::Button: out += std::format("<div id=\"{}\" class=\"btn{}\">{}</div>", ref(), off, escaped(w.text)); break;
    case ui::Kind::Toggle: out += std::format("<div id=\"{}\" class=\"toggle{}\">[{}] {}</div>", ref(), off, w.on ? "x" : "&nbsp;", escaped(w.text)); break;
    case ui::Kind::Selector: {
        const std::string id = ref();
        const std::string option = w.options.empty() ? std::string() : w.options[static_cast<std::size_t>(std::clamp(w.index, 0, static_cast<int>(w.options.size()) - 1))];
        out += "<div class=\"row\">";
        if (!w.text.empty()) out += std::format("<p>{}</p>", escaped(w.text));
        out += std::format("<div id=\"{0}-prev\" class=\"btn arrow\">&lt;</div><div id=\"{0}\" class=\"btn{1}\">{2}</div><div id=\"{0}-next\" class=\"btn arrow\">&gt;</div>",
                           id, off, escaped(option));
        out += "</div>";
        break;
    }
    case ui::Kind::Slider: {
        const std::string id = ref();
        out += "<div class=\"row\">";
        if (!w.text.empty()) out += std::format("<p>{}</p>", escaped(w.text));
        out += std::format("<input type=\"range\" class=\"range\" id=\"{}\" min=\"{}\" max=\"{}\" step=\"{}\" value=\"{}\"/>", id, w.min, w.max,
                           (w.max - w.min) / 100.0f, w.value);
        out += "</div>";
        break;
    }
    }
}

} // namespace

std::string rmlDocument(const ui::Panel& panel, const ui::Theme& theme, std::vector<const ui::Widget*>& refs) {
    refs.clear();
    std::string body;
    widget(panel.root, body, refs);
    return std::format("<rml><head><title>{}</title><style>{}</style></head><body><div class=\"panel\">{}</div></body></rml>", escaped(panel.name),
                       styleSheet(panel, theme), body);
}

} // namespace dangine::ui_rmlui
