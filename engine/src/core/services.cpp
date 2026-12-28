// The service locator (services.h).
#include <dangine/services.h>

#include <dangine/console.h>
#include <dangine/log.h>

#include <algorithm>
#include <format>

namespace dangine {

Services& services() {
    static Services s;
    return s;
}

std::vector<std::string> Services::backendNames(const Entry& e) {
    std::vector<std::string> out;
    for (const auto& [name, make] : e.backends) out.push_back(name);
    return out;
}

void Services::startNull(Entry& e, std::unique_ptr<Service> null) {
    null->backend_ = "null";
    null->start();
    if (e.running) null->takeOver(*e.running), e.running->stop();
    else order_.push_back(&e);
    e.running = std::move(null);
}

bool Services::useBackend(Entry& e, std::string_view name, const std::function<std::unique_ptr<Service>()>& makeNull) {
    if (e.running && e.running->backend_ == name) return true;
    std::unique_ptr<Service> next;
    if (const auto it = e.backends.find(name); it != e.backends.end()) next = it->second();
    else if (name == "null") next = makeNull();
    if (!next) {
        log::warn("services: {} has no backend '{}'", e.name, name);
        return false;
    }
    next->backend_ = std::string(name);
    if (!next->start()) {
        log::warn("services: {} backend '{}' would not start", e.name, name);
        return false;
    }
    if (e.running) {
        next->takeOver(*e.running);
        e.running->stop();
        log::info("services: {} {} -> {}", e.name, e.running->backend_, name);
    } else {
        order_.push_back(&e);
        log::info("services: {} on {}", e.name, name);
    }
    e.running = std::move(next);
    return true;
}

void Services::update(float dt) {
    for (Entry* e : order_)
        if (e->running) e->running->update(dt);
}

void Services::stopAll() {
    for (auto it = order_.rbegin(); it != order_.rend(); ++it) {
        if ((*it)->running) (*it)->running->stop(), (*it)->running.reset();
    }
    order_.clear();
}

std::string Services::describe() {
    std::string out;
    for (const auto& [type, e] : entries_) {
        std::string names;
        for (const std::string& n : backendNames(e)) names += (names.empty() ? "" : ", ") + n;
        out += std::format("{}: {} (backends: null{}{})\n", e.name, e.running ? e.running->backend_ : std::string("not started"),
                           names.empty() ? "" : ", ", names);
        if (e.running)
            if (const std::string d = e.running->describe(); !d.empty()) out += d;
    }
    return out.empty() ? "no services\n" : out;
}

void registerServiceCommands() {
    console().addCommand("services", "services: the engine's services (services.h): each one's backend, the backends it has, its state",
                         [](const Console::Args&, std::string& out) { out += services().describe(); });
}

} // namespace dangine
