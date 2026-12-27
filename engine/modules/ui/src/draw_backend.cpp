// The "draw" backend: panels drawn immediately with the renderer's 2D calls and the engine's font
// (stb_easy_font, one size: the theme's font sizes do not apply). Laid out every frame; the mouse
// hovers and clicks, Up / Down / Tab move the keyboard focus, Enter presses, Left / Right change a
// selector or a slider.
#include <dangine/renderer.h>
#include <dangine/ui/backend.h>

#include <algorithm>
#include <cmath>
#include <map>

namespace dangine::ui {
namespace {

constexpr float kLine = 12.0f; // the engine font's line
constexpr float kArrow = 14.0f; // a selector's < and > buttons

struct Placed {
    const Widget* widget;
    float x, y, w, h;
};

class DrawBackend final : public Backend {
public:
    std::string_view name() const override { return "draw"; }
    void setTheme(const Theme& theme) override { theme_ = theme; }
    void show(int id, const Panel& panel) override {
        if (auto it = panels_.find(id); it != panels_.end()) return void(it->second.panel = panel); // rebuilt: the focus stays
        panels_.emplace(id, Shown{panel});
        order_.push_back(id);
    }
    void hide(int id) override {
        panels_.erase(id);
        std::erase(order_, id);
    }

    void frame(Renderer& r, glm::vec2 canvas, const FrameInput& in, int focused, std::vector<Event>& events) override {
        r_ = &r;
        for (const int id : order_) {
            Shown& s = panels_.at(id);
            if (s.panel.dimBelow) r.drawRect(0.0f, 0.0f, canvas.x, canvas.y, theme_.dim);
            const glm::vec2 size = measure(s.panel.root);
            const float pad = s.panel.frame ? theme_.padding : 0.0f;
            const glm::vec2 outer = size + 2.0f * pad;
            const glm::vec2 at = anchorAt(s.panel.anchor, canvas, outer);
            if (s.panel.frame) {
                r.drawRect(at.x, at.y, outer.x, outer.y, theme_.panel);
                outline(at.x, at.y, outer.x, outer.y, theme_.border);
            }
            placed_.clear();
            place(s.panel.root, at.x + pad, at.y + pad, size.x);
            if (id == focused) input(s, id, in, events);
            for (std::size_t i = 0; i < placed_.size(); ++i) drawWidget(placed_[i], id == focused && interactiveIndex(i) == s.focus, in);
        }
    }

private:
    struct Shown {
        Panel panel;
        int focus = 0; // among the interactive widgets, in order
    };

    glm::vec2 measure(const Widget& w) const {
        switch (w.kind) {
        case Kind::Column:
        case Kind::Row: {
            glm::vec2 s{0.0f};
            for (const Widget& c : w.children) {
                const glm::vec2 m = measure(c);
                if (w.kind == Kind::Column) s.x = std::max(s.x, m.x), s.y += m.y;
                else s.x += m.x, s.y = std::max(s.y, m.y);
            }
            const float gaps = theme_.spacing * static_cast<float>(std::max<std::size_t>(w.children.size(), 1) - 1);
            (w.kind == Kind::Column ? s.y : s.x) += gaps;
            return s;
        }
        case Kind::Label: return {textWidth(w.text), kLine};
        case Kind::Button: return {std::max(textWidth(w.text) + 2.0f * theme_.padding, theme_.buttonWidth), std::max(theme_.buttonHeight, kLine + 4.0f)};
        case Kind::Toggle: return {12.0f + textWidth(w.text), std::max(theme_.buttonHeight, kLine)};
        case Kind::Selector: {
            float widest = 0.0f;
            for (const std::string& o : w.options) widest = std::max(widest, textWidth(o));
            return {labelPart(w) + 2.0f * kArrow + widest + 12.0f, theme_.buttonHeight};
        }
        case Kind::Slider: return {labelPart(w) + 100.0f, theme_.buttonHeight};
        }
        return {0.0f, 0.0f};
    }
    float labelPart(const Widget& w) const { return w.text.empty() ? 0.0f : textWidth(w.text) + 8.0f; }

    // Children of a column centred across `width`; a row's side by side.
    void place(const Widget& w, float x, float y, float width) {
        const glm::vec2 s = measure(w);
        if (w.kind == Kind::Column || w.kind == Kind::Row) {
            float cx = x + (w.kind == Kind::Row ? (width - s.x) * 0.5f : 0.0f), cy = y;
            for (const Widget& c : w.children) {
                const glm::vec2 m = measure(c);
                if (w.kind == Kind::Column) {
                    place(c, x + std::floor((width - m.x) * 0.5f), cy, m.x);
                    cy += m.y + theme_.spacing;
                } else {
                    place(c, cx, y + std::floor((s.y - m.y) * 0.5f), m.x);
                    cx += m.x + theme_.spacing;
                }
            }
            return;
        }
        placed_.push_back({&w, std::floor(x), std::floor(y), s.x, s.y});
    }

    int interactiveIndex(std::size_t placedIndex) const {
        if (!interactive(*placed_[placedIndex].widget)) return -1;
        int n = 0;
        for (std::size_t i = 0; i < placedIndex; ++i) n += interactive(*placed_[i].widget) ? 1 : 0;
        return n;
    }

    static bool inside(const Placed& p, glm::vec2 at) { return at.x >= p.x && at.y >= p.y && at.x < p.x + p.w && at.y < p.y + p.h; }

    void input(Shown& s, int id, const FrameInput& in, std::vector<Event>& events) {
        std::vector<std::size_t> focusable;
        for (std::size_t i = 0; i < placed_.size(); ++i)
            if (interactive(*placed_[i].widget)) focusable.push_back(i);
        if (focusable.empty()) return;
        const int n = static_cast<int>(focusable.size());
        s.focus = std::clamp(s.focus, 0, n - 1);
        if (in.down || in.tab) s.focus = (s.focus + 1) % n;
        if (in.up) s.focus = (s.focus + n - 1) % n;
        for (int k = 0; k < n; ++k) // the mouse moves the focus too
            if (inside(placed_[focusable[static_cast<std::size_t>(k)]], in.pointer)) s.focus = k;
        const Placed& p = placed_[focusable[static_cast<std::size_t>(s.focus)]];
        Widget& w = *ui::find(s.panel.root, p.widget->id); // our copy: changed at once, the manager's model by the event
        const bool clickedHere = in.clicked && inside(p, in.pointer);
        int step = in.right ? 1 : in.left ? -1 : 0;
        switch (w.kind) {
        case Kind::Button:
            if (clickedHere || in.accept) events.push_back({Event::Type::Clicked, id, w.id});
            break;
        case Kind::Toggle:
            if (clickedHere || in.accept) w.on = !w.on, events.push_back({Event::Type::Changed, id, w.id, w.on, w.index, w.value});
            break;
        case Kind::Selector:
            if (clickedHere) step = in.pointer.x < p.x + labelPart(w) + kArrow ? -1 : in.pointer.x > p.x + p.w - kArrow ? 1 : 0;
            if (step != 0 && !w.options.empty()) {
                const int count = static_cast<int>(w.options.size());
                w.index = (w.index + step + count) % count;
                events.push_back({Event::Type::Changed, id, w.id, w.on, w.index, w.value});
            }
            break;
        case Kind::Slider: {
            float v = w.value;
            const float bx = p.x + labelPart(w), bw = p.w - labelPart(w);
            if (in.pointerDown && inside(p, in.pointer) && bw > 0.0f) v = w.min + (w.max - w.min) * std::clamp((in.pointer.x - bx) / bw, 0.0f, 1.0f);
            if (step != 0) v = std::clamp(v + 0.1f * static_cast<float>(step) * (w.max - w.min), w.min, w.max);
            if (v != w.value) w.value = v, events.push_back({Event::Type::Changed, id, w.id, w.on, w.index, w.value});
            break;
        }
        default: break;
        }
    }

    void drawWidget(const Placed& p, bool focused, const FrameInput& in) {
        const Widget& w = *p.widget;
        const glm::vec4 text = w.enabled ? theme_.text : theme_.textDisabled;
        const float ty = p.y + std::floor((p.h - kLine) * 0.5f) + 2.0f;
        const bool hover = w.enabled && inside(p, in.pointer);
        switch (w.kind) {
        case Kind::Label: r_->drawText(p.x, p.y + 2.0f, w.text, w.style == "title" ? theme_.title : text); break;
        case Kind::Button:
            r_->drawRect(p.x, p.y, p.w, p.h, hover || focused ? theme_.buttonHover : theme_.button);
            outline(p.x, p.y, p.w, p.h, focused ? theme_.focus : theme_.border);
            r_->drawText(p.x + std::floor((p.w - textWidth(w.text)) * 0.5f), ty, w.text, w.enabled ? theme_.buttonText : theme_.textDisabled);
            break;
        case Kind::Toggle:
            outline(p.x, p.y + std::floor((p.h - 9.0f) * 0.5f), 9.0f, 9.0f, focused ? theme_.focus : theme_.border);
            if (w.on) r_->drawRect(p.x + 2.0f, p.y + std::floor((p.h - 9.0f) * 0.5f) + 2.0f, 5.0f, 5.0f, text);
            r_->drawText(p.x + 12.0f, ty, w.text, text);
            break;
        case Kind::Selector: {
            const float lx = p.x + labelPart(w);
            if (!w.text.empty()) r_->drawText(p.x, ty, w.text, text);
            const std::string& option = w.options.empty() ? std::string() : w.options[static_cast<std::size_t>(std::clamp(w.index, 0, static_cast<int>(w.options.size()) - 1))];
            r_->drawRect(lx, p.y, p.x + p.w - lx, p.h, hover || focused ? theme_.buttonHover : theme_.button);
            outline(lx, p.y, p.x + p.w - lx, p.h, focused ? theme_.focus : theme_.border);
            r_->drawText(lx + 4.0f, ty, "<", text);
            r_->drawText(p.x + p.w - kArrow + 4.0f, ty, ">", text);
            r_->drawText(std::floor((lx + kArrow + p.x + p.w - kArrow - textWidth(option)) * 0.5f), ty, option, text);
            break;
        }
        case Kind::Slider: {
            const float bx = p.x + labelPart(w), bw = p.w - labelPart(w);
            if (!w.text.empty()) r_->drawText(p.x, ty, w.text, text);
            r_->drawRect(bx, p.y + p.h * 0.5f - 1.0f, bw, 2.0f, theme_.border);
            const float t = w.max > w.min ? (w.value - w.min) / (w.max - w.min) : 0.0f;
            r_->drawRect(bx + t * bw - 3.0f, p.y + 2.0f, 6.0f, p.h - 4.0f, focused ? theme_.focus : text);
            break;
        }
        default: break;
        }
    }

    void outline(float x, float y, float w, float h, const glm::vec4& c) {
        const float t = std::max(theme_.borderWidth, 1.0f);
        r_->drawRect(x, y, w, t, c);
        r_->drawRect(x, y + h - t, w, t, c);
        r_->drawRect(x, y + t, t, h - 2.0f * t, c);
        r_->drawRect(x + w - t, y + t, t, h - 2.0f * t, c);
    }

    glm::vec2 anchorAt(Anchor a, glm::vec2 canvas, glm::vec2 size) const {
        const float m = theme_.padding * 2.0f;
        const float left = m, cx = std::floor((canvas.x - size.x) * 0.5f), right = canvas.x - size.x - m;
        const float top = m, cy = std::floor((canvas.y - size.y) * 0.5f), bottom = canvas.y - size.y - m;
        switch (a) {
        case Anchor::Centre: return {cx, cy};
        case Anchor::Top: return {cx, top};
        case Anchor::Bottom: return {cx, bottom};
        case Anchor::Left: return {left, cy};
        case Anchor::Right: return {right, cy};
        case Anchor::TopLeft: return {left, top};
        case Anchor::TopRight: return {right, top};
        case Anchor::BottomLeft: return {left, bottom};
        case Anchor::BottomRight: return {right, bottom};
        }
        return {cx, cy};
    }

    Theme theme_;
    std::map<int, Shown> panels_;
    std::vector<int> order_;
    std::vector<Placed> placed_;
    Renderer* r_ = nullptr;
};

} // namespace

std::unique_ptr<Backend> makeDrawBackend() { return std::make_unique<DrawBackend>(); }

} // namespace dangine::ui
