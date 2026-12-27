#include <dangine/ui/panel_manager.h>

#include <dangine/input.h>
#include <dangine/renderer.h>

#include <algorithm>
#include <utility>

namespace dangine::ui {

Panel& Mediator::panel() { return *manager_->panel(id_); }
void Mediator::changed() { manager_->changed(id_); }
void Mediator::close() { manager_->close(id_); }
PanelManager& Mediator::manager() { return *manager_; }

PanelManager::~PanelManager() { closeAll(); }

void PanelManager::setBackend(std::unique_ptr<Backend> backend) {
    if (backend_)
        for (const Open& o : open_) backend_->hide(o.id);
    backend_ = std::move(backend);
    if (!backend_) return;
    backend_->setTheme(theme_);
    for (const Open& o : open_) backend_->show(o.id, o.panel);
}

void PanelManager::setTheme(const Theme& theme) {
    theme_ = theme;
    if (!backend_) return;
    backend_->setTheme(theme_);
    for (const Open& o : open_) backend_->show(o.id, o.panel); // restyled
}

void PanelManager::define(std::string name, std::function<Opened()> make) {
    for (auto& [n, m] : defined_)
        if (n == name) return void(m = std::move(make));
    defined_.emplace_back(std::move(name), std::move(make));
}

int PanelManager::open(std::string_view name) {
    for (const auto& [n, make] : defined_)
        if (n == name && make) return open(make());
    return -1;
}

int PanelManager::open(Opened opened) {
    const int id = nextId_++;
    if (opened.mediator) opened.mediator->manager_ = this, opened.mediator->id_ = id;
    open_.push_back({id, std::move(opened.panel), std::move(opened.mediator)});
    if (backend_) backend_->show(id, open_.back().panel);
    return id;
}

void PanelManager::close(int id) {
    if (Open* o = find(id)) o->closing = true; // removed after the events being handed out
}

void PanelManager::closeAll() {
    for (Open& o : open_) o.closing = true;
    sweep();
}

std::string PanelManager::top() const {
    for (auto it = open_.rbegin(); it != open_.rend(); ++it)
        if (!it->closing) return it->panel.name;
    return {};
}

bool PanelManager::isOpen(std::string_view name) const {
    return std::any_of(open_.begin(), open_.end(), [&](const Open& o) { return !o.closing && o.panel.name == name; });
}

Panel* PanelManager::panel(int id) {
    Open* o = find(id);
    return o ? &o->panel : nullptr;
}

void PanelManager::changed(int id) {
    if (Open* o = find(id); o && backend_) backend_->show(id, o->panel);
}

void PanelManager::frame(Renderer& r, glm::vec2 canvas) {
    Input& in = input();
    FrameInput f;
    const glm::vec2 ui = r.uiSize(), at = in.pointer();
    if (at.x >= 0.0f && ui.x > 0.0f && ui.y > 0.0f) f.pointer = at / ui * canvas;
    f.pointerDown = in.pointerDown(0);
    f.clicked = in.pointerClicked();
    f.up = in.pressed(Key::Up), f.down = in.pressed(Key::Down);
    f.left = in.pressed(Key::Left), f.right = in.pressed(Key::Right);
    f.accept = in.pressed(Key::Return), f.tab = in.pressed(Key::Tab);
    frame(r, canvas, f);
}

void PanelManager::frame(Renderer& r, glm::vec2 canvas, const FrameInput& input) {
    sweep();
    if (!backend_) return;
    int focused = -1;
    for (auto it = open_.rbegin(); it != open_.rend(); ++it)
        if (!it->closing) {
            focused = it->id;
            break;
        }
    std::vector<Event> events;
    backend_->frame(r, canvas, input, focused, events);
    dispatch(events);
    sweep();
}

void PanelManager::dispatch(const std::vector<Event>& events) {
    for (const Event& e : events) {
        Open* o = find(e.panel);
        if (!o || o->closing) continue;
        if (e.type == Event::Type::Changed) // the model stays the truth: the widget takes its new state
            if (Widget* w = ui::find(o->panel.root, e.id)) w->on = e.on, w->index = e.index, w->value = e.value;
        if (!o->mediator) continue;
        Mediator* m = o->mediator.get(); // `o` may move: a mediator can open another panel
        m->onEvent(e);
    }
}

bool PanelManager::back() {
    for (auto it = open_.rbegin(); it != open_.rend(); ++it) {
        if (it->closing) continue;
        const bool taken = it->mediator && it->mediator->onBack();
        sweep();
        return taken;
    }
    return false;
}

PanelManager::Open* PanelManager::find(int id) {
    for (Open& o : open_)
        if (o.id == id) return &o;
    return nullptr;
}

void PanelManager::sweep() {
    for (const Open& o : open_)
        if (o.closing && backend_) backend_->hide(o.id);
    std::erase_if(open_, [](const Open& o) { return o.closing; });
}

} // namespace dangine::ui
