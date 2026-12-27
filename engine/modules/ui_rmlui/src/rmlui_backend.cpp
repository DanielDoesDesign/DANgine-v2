#include <dangine/ui_rmlui/rmlui_backend.h>

#include "rml_document.h"
#include "rmlui_interfaces.h"

#include <dangine/log.h>
#include <dangine/ui/backend.h>

#include <RmlUi/Core.h>
#include <RmlUi/Core/EventListener.h>

#include <charconv>
#include <cmath>
#include <map>
#include <set>

namespace dangine::ui_rmlui {
namespace {

class RmlBackend final : public ui::Backend, public Rml::EventListener {
public:
    RmlBackend() {
        ensureRmlUi();
        static int count = 0;
        name_ = "dangine_ui_" + std::to_string(++count);
        context_ = Rml::CreateContext(name_, Rml::Vector2i(640, 400));
        if (!context_) log::error("rmlui: cannot create a context");
    }
    ~RmlBackend() override {
        for (auto& [id, d] : docs_)
            if (d.doc) d.doc->Close();
        docs_.clear();
        if (context_) Rml::RemoveContext(name_);
    }

    std::string_view name() const override { return "rmlui"; }

    void setTheme(const ui::Theme& theme) override {
        theme_ = theme;
        ensureFont(theme_.font);
    }

    void show(int id, const ui::Panel& panel) override {
        if (!context_) return;
        if (inEvent_) { // not from inside RmlUi's own event: after it
            docs_[id].panel = panel;
            rebuild_.insert(id);
            return;
        }
        Doc& d = docs_[id];
        std::string focus;
        if (d.doc) {
            if (Rml::Element* f = context_->GetFocusElement(); f && f->GetOwnerDocument() == d.doc) focus = f->GetId();
            d.doc->Close();
            d.doc = nullptr;
        }
        if (&d.panel != &panel) d.panel = panel;
        const std::string rml = rmlDocument(d.panel, theme_, d.refs);
        d.doc = context_->LoadDocumentFromMemory(rml, "[" + d.panel.name + "]");
        if (!d.doc) return log::error("rmlui: panel '{}' did not build", d.panel.name);
        d.doc->AddEventListener(Rml::EventId::Click, this);
        d.doc->AddEventListener(Rml::EventId::Change, this);
        d.doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        if (Rml::Element* e = focus.empty() ? nullptr : d.doc->GetElementById(focus)) e->Focus();
        else focusFirst(d);
    }

    void hide(int id) override {
        auto it = docs_.find(id);
        if (it == docs_.end()) return;
        if (it->second.doc) it->second.doc->Close();
        docs_.erase(it);
    }

    void frame(Renderer& r, glm::vec2 canvas, const ui::FrameInput& in, int focused, std::vector<ui::Event>& events) override {
        if (!context_) return;
        context_->SetDimensions(Rml::Vector2i(static_cast<int>(std::lround(canvas.x)), static_cast<int>(std::lround(canvas.y))));
        events_ = &events;
        Doc* top = nullptr;
        if (auto it = docs_.find(focused); it != docs_.end()) top = &it->second;
        if (top && top->doc) {
            Rml::Element* f = context_->GetFocusElement();
            if (!f || f->GetOwnerDocument() != top->doc) focusFirst(*top); // the keyboard belongs to the top panel
        }
        inEvent_ = true;
        if (in.pointer.x >= 0.0f) context_->ProcessMouseMove(static_cast<int>(in.pointer.x), static_cast<int>(in.pointer.y), 0);
        if (in.clicked && !wasDown_) context_->ProcessMouseButtonDown(0, 0);
        if (!in.pointerDown && (wasDown_ || in.clicked)) context_->ProcessMouseButtonUp(0, 0);
        wasDown_ = in.pointerDown;
        if (top) keys(*top, in);
        inEvent_ = false;
        events_ = nullptr;

        context_->Update();
        setRenderTarget(&r);
        context_->Render();
        r.setUIClip(glm::vec4(0.0f));
        setRenderTarget(nullptr);

        for (const int id : std::exchange(rebuild_, {})) // toggles and selectors show their new state
            if (auto it = docs_.find(id); it != docs_.end()) show(id, it->second.panel);
    }

    void ProcessEvent(Rml::Event& event) override {
        Rml::Element* e = event.GetTargetElement();
        while (e && e->GetId().rfind('w', 0) != 0) e = e->GetParentNode();
        if (!e || !events_) return;
        const std::string elementId = e->GetId();
        int index = -1;
        const char* first = elementId.data() + 1;
        const auto [end, ec] = std::from_chars(first, elementId.data() + elementId.size(), index);
        if (ec != std::errc()) return;
        const std::string part(end, elementId.data() + elementId.size()); // "", "-prev", "-next"
        for (auto& [id, d] : docs_) {
            if (d.doc != e->GetOwnerDocument() || index < 0 || index >= static_cast<int>(d.refs.size())) continue;
            ui::Widget* w = ui::find(d.panel.root, d.refs[static_cast<std::size_t>(index)]->id);
            if (!w || !w->enabled) return;
            const bool click = event.GetId() == Rml::EventId::Click;
            switch (w->kind) {
            case ui::Kind::Button:
                if (click) events_->push_back({ui::Event::Type::Clicked, id, w->id});
                break;
            case ui::Kind::Toggle:
                if (!click) break;
                w->on = !w->on;
                changed(id, *w);
                break;
            case ui::Kind::Selector: {
                if (!click || w->options.empty()) break;
                const int n = static_cast<int>(w->options.size());
                w->index = (w->index + (part == "-prev" ? n - 1 : 1)) % n;
                changed(id, *w);
                break;
            }
            case ui::Kind::Slider:
                if (event.GetId() != Rml::EventId::Change) break;
                w->value = event.GetParameter<float>("value", w->value);
                events_->push_back({ui::Event::Type::Changed, id, w->id, w->on, w->index, w->value});
                break;
            default: break;
            }
            return;
        }
    }

private:
    struct Doc {
        ui::Panel panel;
        Rml::ElementDocument* doc = nullptr;
        std::vector<const ui::Widget*> refs; // into `panel`: element "w<N>" is refs[N]
    };

    void changed(int id, const ui::Widget& w) {
        events_->push_back({ui::Event::Type::Changed, id, w.id, w.on, w.index, w.value});
        rebuild_.insert(id);
    }

    void focusFirst(Doc& d) {
        for (std::size_t i = 0; i < d.refs.size(); ++i)
            if (ui::interactive(*d.refs[i]))
                if (Rml::Element* e = d.doc->GetElementById("w" + std::to_string(i))) return void(e->Focus());
    }

    void keys(Doc& d, const ui::FrameInput& in) {
        if (in.up) context_->ProcessKeyDown(Rml::Input::KI_UP, 0);
        if (in.down) context_->ProcessKeyDown(Rml::Input::KI_DOWN, 0);
        if (in.tab) context_->ProcessKeyDown(Rml::Input::KI_TAB, 0);
        Rml::Element* f = context_->GetFocusElement();
        if (!f || f->GetOwnerDocument() != d.doc) return;
        if (in.left || in.right) {
            const std::string id = f->GetId();
            if (f->GetTagName() == "input") context_->ProcessKeyDown(in.left ? Rml::Input::KI_LEFT : Rml::Input::KI_RIGHT, 0);
            else if (Rml::Element* arrow = d.doc->GetElementById(id + (in.left ? "-prev" : "-next"))) arrow->Click(); // a selector
        }
        if (in.accept) f->Click();
    }

    std::string name_;
    Rml::Context* context_ = nullptr;
    ui::Theme theme_;
    std::map<int, Doc> docs_;
    std::set<int> rebuild_;
    std::vector<ui::Event>* events_ = nullptr;
    bool inEvent_ = false;
    bool wasDown_ = false;
};

} // namespace

void registerBackend() {
    ui::registerBackend("rmlui", [] { return std::make_unique<RmlBackend>(); });
}

} // namespace dangine::ui_rmlui
