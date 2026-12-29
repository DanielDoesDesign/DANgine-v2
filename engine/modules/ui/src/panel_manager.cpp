// The panel manager and mediators on RmlUi (panel_manager.h).
#include <dangine/ui/panel_manager.h>

#include "rmlui_interfaces.h"

#include <dangine/cvar.h>
#include <dangine/input.h>
#include <dangine/log.h>
#include <dangine/renderer.h>
#include <dangine/ui/ui.h>
#include <dangine/ui/ui_sounds.h>

#include <RmlUi/Core.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <utility>

namespace dangine::ui {

std::vector<PanelManager*>& liveManagers() {
    static std::vector<PanelManager*> list;
    return list;
}

namespace {

// Text without markup, spaces folded: a button's label for ui_panels.
std::string plain(const std::string& rml) {
    std::string out;
    bool tag = false, space = false;
    for (const char c : rml) {
        if (c == '<') tag = true;
        else if (c == '>') tag = false;
        else if (!tag) {
            const bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
            if (ws) space = !out.empty();
            else {
                if (space) out += ' ';
                out += c, space = false;
            }
        }
    }
    return out;
}

} // namespace

Rml::ElementDocument* Mediator::document() { return manager_->document(id_); }
Rml::Element* Mediator::element(std::string_view id) {
    Rml::ElementDocument* doc = document();
    return doc ? doc->GetElementById(Rml::String(id)) : nullptr;
}
void Mediator::setText(std::string_view id, std::string_view text) {
    if (Rml::Element* e = element(id)) {
        std::string escaped;
        for (const char c : text) {
            if (c == '<') escaped += "&lt;";
            else if (c == '>') escaped += "&gt;";
            else if (c == '&') escaped += "&amp;";
            else escaped += c;
        }
        e->SetInnerRML(escaped);
    }
}
void Mediator::close() { manager_->close(id_); }
PanelManager& Mediator::manager() { return *manager_; }

PanelManager::PanelManager(Rml::RenderInterface* render) {
    ensureRmlUi();
    static int count = 0;
    contextName_ = "dangine_ui_" + std::to_string(++count);
    sounds_ = render == nullptr; // the studio's preview stays silent
    context_ = Rml::CreateContext(contextName_, Rml::Vector2i(640, 400), render);
    if (!context_) log::error("ui: cannot create a RmlUi context");
    liveManagers().push_back(this);
}

PanelManager::~PanelManager() {
    if (rmlShutDown()) open_.clear(), context_ = nullptr; // RmlUi already freed its documents and contexts
    closeAll();
    if (context_) Rml::RemoveContext(contextName_);
    std::erase(liveManagers(), this);
}

void PanelManager::define(std::string name, std::function<std::unique_ptr<Mediator>()> make) {
    for (auto& [n, m] : defined_)
        if (n == name) return void(m = std::move(make));
    defined_.emplace_back(std::move(name), std::move(make));
}

int PanelManager::open(std::string_view name) {
    const auto it = std::find_if(defined_.begin(), defined_.end(), [&](const auto& d) { return d.first == name; });
    if (it == defined_.end()) return -1;
    const int id = nextId_++;
    std::unique_ptr<Mediator> mediator = it->second ? it->second() : nullptr;
    if (mediator) mediator->manager_ = this, mediator->id_ = id;
    open_.push_back({id, std::string(name), nullptr, std::move(mediator)});
    if (!load(open_.back())) {
        open_.pop_back();
        return -1;
    }
    return id;
}

bool PanelManager::load(Open& o) {
    if (!context_) return false;
    if (o.doc) o.doc->Close(), o.doc = nullptr;
    const std::filesystem::path file = std::filesystem::path(root()) / "panels" / (o.name + ".rml");
    std::ifstream f(file, std::ios::binary);
    if (!f) {
        log::error("ui: no panel document {}", file.generic_string());
        return false;
    }
    std::string rml((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    theme_ = currentTheme();
    if (const std::size_t head = rml.find("<head>"); head != std::string::npos && !theme_.empty()) // the theme in front of the panel's own styles
        rml.insert(head + 6, std::format("<link type=\"text/rcss\" href=\"../themes/{}.rcss\"/>", theme_));
    o.doc = context_->LoadDocumentFromMemory(rml, file.generic_string()); // its URL: the links beside it resolve from there
    if (!o.doc) {
        log::error("ui: panel {} did not load", file.generic_string());
        return false;
    }
    o.doc->AddEventListener(Rml::EventId::Click, this);
    o.doc->AddEventListener(Rml::EventId::Change, this);
    o.doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    focusFirst(o);
    if (o.mediator) o.mediator->onOpen();
    return true;
}

namespace {
// The button `e` is or is inside (ui_sounds.h): null when none.
Rml::Element* buttonOf(Rml::Element* e) {
    for (; e && e != e->GetOwnerDocument(); e = e->GetParentNode()) {
        const Rml::String& tag = e->GetTagName();
        if (tag == "button" || tag == "select" || e->IsClassSet("btn") || e->HasAttribute("clickable")) return e;
    }
    return nullptr;
}
} // namespace

void PanelManager::sound(UiSound s) const {
    if (sounds_) playUiSound(s);
}

void PanelManager::focusFirst(Open& o) {
    if (!o.doc) return;
    Rml::Element* e = o.doc->QuerySelector("[autofocus]");
    if (!e) e = o.doc->QuerySelector(".btn, button, input");
    if (e) e->Focus();
}

void PanelManager::close(int id) {
    if (Open* o = find(id)) o->closing = true; // removed after the events being handed out
}

void PanelManager::closeAll() {
    for (Open& o : open_) o.closing = true;
    sweep();
}

bool PanelManager::empty() const {
    return std::none_of(open_.begin(), open_.end(), [](const Open& o) { return !o.closing; });
}

std::string PanelManager::top() const {
    for (auto it = open_.rbegin(); it != open_.rend(); ++it)
        if (!it->closing) return it->name;
    return {};
}

bool PanelManager::isOpen(std::string_view name) const {
    return std::any_of(open_.begin(), open_.end(), [&](const Open& o) { return !o.closing && o.name == name; });
}

Rml::ElementDocument* PanelManager::document(int id) {
    Open* o = find(id);
    return o ? o->doc : nullptr;
}

void PanelManager::reload() {
    Rml::Factory::ClearStyleSheetCache(); // the .rcss files as they are now
    Rml::Factory::ClearTemplateCache();
    for (Open& o : open_)
        if (!o.closing) load(o);
}

void PanelManager::frame(const Canvas2D& target, glm::vec2 canvas) {
    Input& in = input();
    FrameInput f;
    const glm::vec2 ui = target.renderer().uiSize(), at = in.pointer(); // the pointer is in pixel 2d's UI pixels
    if (at.x >= 0.0f && ui.x > 0.0f && ui.y > 0.0f) f.pointer = at / ui * canvas;
    f.pointerDown = in.pointerDown(0);
    f.clicked = in.pointerClicked();
    f.up = in.pressed(Key::Up), f.down = in.pressed(Key::Down);
    f.left = in.pressed(Key::Left), f.right = in.pressed(Key::Right);
    f.accept = in.pressed(Key::Return), f.tab = in.pressed(Key::Tab);
    frame(target, canvas, f);
}

void PanelManager::frame(const Canvas2D& target, glm::vec2 canvas, const FrameInput& input) {
    static const CVar* allowed = cvars().find("ui_high_res");
    if (highRes_ && (!allowed || allowed->asBool())) { // the window's pixels per canvas pixel: RmlUi lays out and draws text at that size
        const glm::vec2 px = target.renderer().screenLayerPixels(); // last frame's: the hud's window pixels
        density_ = canvas.y > 0.0f && px.y > canvas.y ? px.y / canvas.y : 1.0f;
    } else {
        density_ = 1.0f;
    }
    update(canvas, input);
    if (!context_) return;
    context_->Update();
    setRenderTarget(&target);
    setRenderScale(1.0f / density_);
    context_->Render();
    setRenderScale(1.0f);
    target.setClip(glm::vec4(0.0f));
    setRenderTarget(nullptr);
}

void PanelManager::update(glm::vec2 canvas, const FrameInput& in) {
    sweep();
    if (!context_) return;
    if (currentTheme() != theme_ && !open_.empty()) reload(); // ui_theme changed
    context_->SetDimensions(Rml::Vector2i(static_cast<int>(std::lround(canvas.x * density_)), static_cast<int>(std::lround(canvas.y * density_))));
    if (context_->GetDensityIndependentPixelRatio() != density_) context_->SetDensityIndependentPixelRatio(density_); // 1dp = a canvas pixel
    Open* top = topOpen();
    if (top && top->doc) {
        Rml::Element* f = context_->GetFocusElement();
        if (!f || f->GetOwnerDocument() != top->doc) focusFirst(*top); // the keyboard belongs to the top panel
    }
    if (in.pointer.x >= 0.0f) context_->ProcessMouseMove(static_cast<int>(in.pointer.x * density_), static_cast<int>(in.pointer.y * density_), 0);
    if (in.clicked && !wasDown_) context_->ProcessMouseButtonDown(0, 0);
    if (!in.pointerDown && (wasDown_ || in.clicked)) context_->ProcessMouseButtonUp(0, 0);
    wasDown_ = in.pointerDown;
    for (std::size_t i = 0; i < open_.size(); ++i) // by index: onFrame may open a panel
        if (!open_[i].closing && open_[i].doc && open_[i].mediator) open_[i].mediator->onFrame();
    if (top && top->doc) {
        if (in.up) context_->ProcessKeyDown(Rml::Input::KI_UP, 0); // RCSS `nav` moves the focus
        if (in.down) context_->ProcessKeyDown(Rml::Input::KI_DOWN, 0);
        if (in.tab) context_->ProcessKeyDown(Rml::Input::KI_TAB, 0);
        Rml::Element* f = context_->GetFocusElement();
        if (f && f->GetOwnerDocument() == top->doc) {
            if ((in.left || in.right) && f->GetTagName() == "input") context_->ProcessKeyDown(in.left ? Rml::Input::KI_LEFT : Rml::Input::KI_RIGHT, 0);
            if (in.accept) f->Click();
        }
    }
    // ui_hover: the pointer onto a button, or the keys moving the focus onto one (not the panel's first focus).
    Rml::Element* hovered = buttonOf(context_->GetHoverElement());
    if (hovered && hovered != hovered_ && !hovered->HasAttribute("disabled")) sound(UiSound::Hover);
    hovered_ = hovered;
    Rml::Element* focused = context_->GetFocusElement();
    if ((in.up || in.down || in.tab) && focused && focused != focused_ && buttonOf(focused)) sound(UiSound::Hover);
    focused_ = focused;
    dispatchPending();
    sweep();
}

void PanelManager::ProcessEvent(Rml::Event& event) {
    Rml::Element* e = event.GetTargetElement();
    if (Rml::Element* b = buttonOf(event.GetTargetElement()); b && ownsDocument(b->GetOwnerDocument())) {
        const bool select = b->GetTagName() == "select";
        if (event.GetId() == Rml::EventId::Click) sound(b->HasAttribute("disabled") ? UiSound::Error : select ? UiSound::DropdownOpen : UiSound::Down);
        else if (select) sound(UiSound::DropdownSelect);
    }
    if (Rml::Element* t = event.GetTargetElement(); event.GetId() == Rml::EventId::Change && t && t->GetTagName() == "input" &&
        t->GetAttribute<Rml::String>("type", "") == "range" && ownsDocument(t->GetOwnerDocument())) sound(UiSound::Slider);
    while (e && e->GetId().empty() && e != e->GetOwnerDocument()) e = e->GetParentNode();
    if (!e || e->GetId().empty() || e->HasAttribute("disabled")) return;
    for (const Open& o : open_) {
        if (o.closing || o.doc != e->GetOwnerDocument()) continue;
        Event ev;
        ev.panel = o.id;
        ev.id = e->GetId();
        if (event.GetId() == Rml::EventId::Change) ev.type = Event::Type::Changed, ev.value = event.GetParameter<Rml::String>("value", "");
        pending_.push_back(std::move(ev));
        return;
    }
}

bool PanelManager::pointerOverPanel() const {
    if (!context_ || open_.empty()) return false;
    const Rml::Element* hover = context_->GetHoverElement();
    return hover && hover != hover->GetOwnerDocument(); // a document is its <body>
}

bool PanelManager::clickElement(std::string_view id) {
    for (auto it = open_.rbegin(); it != open_.rend(); ++it) {
        if (it->closing || !it->doc) continue;
        if (Rml::Element* e = it->doc->GetElementById(Rml::String(id))) {
            e->Click(); // the click event: ProcessEvent queues it (and plays its sound)
            dispatchPending();
            sweep();
            return true;
        }
    }
    return false;
}

bool PanelManager::ownsDocument(const Rml::ElementDocument* doc) const {
    for (const Open& o : open_)
        if (!o.closing && o.doc == doc) return true;
    return false;
}

void PanelManager::dispatchPending() {
    for (const Event& e : std::exchange(pending_, {})) {
        Open* o = find(e.panel);
        if (!o || o->closing || !o->mediator) continue;
        Mediator* m = o->mediator.get(); // `o` may move: a mediator can open another panel
        m->onEvent(e);
    }
}

bool PanelManager::back() {
    Open* top = topOpen();
    if (!top) return false;
    sound(UiSound::Cancel); // UISoundRouter: ui_cancel
    const bool taken = top->mediator && top->mediator->onBack();
    sweep();
    return taken;
}

std::string PanelManager::describe() const {
    std::string out;
    const Rml::Element* focus = context_ ? context_->GetFocusElement() : nullptr;
    for (const Open& o : open_) {
        if (o.closing || !o.doc) continue;
        const Rml::Element* hover = context_ ? context_->GetHoverElement() : nullptr;
        while (hover && hover->GetId().empty() && hover != hover->GetOwnerDocument()) hover = hover->GetParentNode();
        out += std::format("panel {} (id {}, theme {}{}), focus: {}, hover: {}\n", o.name, o.id, theme_,
                           highRes_ ? std::format(", density {:.2f}", density_) : std::string(),
                           focus && focus->GetOwnerDocument() == o.doc ? focus->GetId() : std::string("-"),
                           hover && hover->GetOwnerDocument() == o.doc && !hover->GetId().empty() ? hover->GetId() : std::string("-"));
        Rml::ElementList list;
        o.doc->QuerySelectorAll(list, "[id]");
        for (Rml::Element* e : list) {
            const Rml::Vector2f at = e->GetAbsoluteOffset(Rml::BoxArea::Border), size = e->GetBox().GetSize(Rml::BoxArea::Border);
            out += std::format("  {}{}{}: {}  at ({:.0f}, {:.0f}) {:.0f}x{:.0f}\n", e->GetId(), e->HasAttribute("disabled") ? " (disabled)" : "",
                               e->IsVisible(true) ? "" : " (hidden)", // display none, itself or a parent
                               plain(e->GetInnerRML()), at.x / density_, at.y / density_, size.x / density_, size.y / density_); // canvas pixels
        }
    }
    return out;
}

PanelManager::Open* PanelManager::find(int id) {
    for (Open& o : open_)
        if (o.id == id) return &o;
    return nullptr;
}

PanelManager::Open* PanelManager::topOpen() {
    for (auto it = open_.rbegin(); it != open_.rend(); ++it)
        if (!it->closing) return &*it;
    return nullptr;
}

void PanelManager::sweep() {
    for (Open& o : open_)
        if (o.closing && o.doc) o.doc->Close(), o.doc = nullptr;
    std::erase_if(open_, [](const Open& o) { return o.closing; });
}

} // namespace dangine::ui
