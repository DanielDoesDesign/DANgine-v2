#pragma once
// The service locator (docs/engine/services.md): engine-wide services reached through one place and
// swapped behind it. A service is an interface (deriving Service) with backends registered by name;
// the engine makes the locator at the start of run(), each service starts on its default backend
// (a null one at least), updates every frame, and stops in reverse order at exit.
//
//   registerBackend<AudioService>("simulated", [] { return std::make_unique<SimulatedAudio>(); });
//   services().use<AudioService>("simulated");     // start it (the old one hands over its state)
//   services().get<AudioService>().play("disc_shoot");
//
// get<I>() never fails: with no backend in use it starts I's default (I::kDefaultBackend), and with
// none of that name registered, I::makeNull().
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <typeindex>
#include <vector>

namespace dangine {

class Service {
public:
    virtual ~Service() = default;
    virtual bool start() { return true; } // false: the backend cannot run here (the locator falls back)
    virtual void stop() {}
    virtual void update(float dt) {}     // every frame, real seconds
    virtual std::string describe() const { return {}; }
    const std::string& backend() const { return backend_; }
    // A swap: the new backend takes over what should survive it (settings, what was playing).
    virtual void takeOver(Service& previous) {}

private:
    friend class Services;
    std::string backend_;
};

class Services {
public:
    using Factory = std::function<std::unique_ptr<Service>()>;

    // Backends of a service, by name (registering a name again replaces it).
    template <class I> void registerBackend(std::string name, std::function<std::unique_ptr<I>()> make) {
        entry<I>(I::kServiceName).backends[std::move(name)] = [make = std::move(make)]() -> std::unique_ptr<Service> { return make(); };
    }
    template <class I> std::vector<std::string> backends() { return backendNames(entry<I>(I::kServiceName)); }

    // Starts the backend `name` for I (the running one stops after handing over). False: no such
    // backend, or it would not start (the running one stays).
    template <class I> bool use(std::string_view name) { return useBackend(entry<I>(I::kServiceName), name, [] { return I::makeNull(); }); }

    template <class I> I& get() {
        Entry& e = entry<I>(I::kServiceName);
        if (!e.running && !useBackend(e, I::kDefaultBackend, [] { return I::makeNull(); })) startNull(e, I::makeNull());
        return static_cast<I&>(*e.running);
    }
    template <class I> bool running() const {
        const auto it = entries_.find(std::type_index(typeid(I)));
        return it != entries_.end() && it->second.running;
    }

    void update(float dt);   // every running service, in the order they started
    void stopAll();          // in reverse order (the engine, at exit)
    std::string describe();  // each service: its backend, the backends there are, its state

private:
    struct Entry {
        std::string name;
        std::map<std::string, Factory, std::less<>> backends;
        std::unique_ptr<Service> running;
    };
    template <class I> Entry& entry(const char* name) {
        Entry& e = entries_[std::type_index(typeid(I))];
        if (e.name.empty()) e.name = name;
        return e;
    }
    static std::vector<std::string> backendNames(const Entry& e);
    bool useBackend(Entry& e, std::string_view name, const std::function<std::unique_ptr<Service>()>& makeNull);
    void startNull(Entry& e, std::unique_ptr<Service> null);

    std::map<std::type_index, Entry> entries_;
    std::vector<Entry*> order_; // as started
};

Services& services();

// Shorthand: services().registerBackend<I>(...).
template <class I> void registerBackend(std::string name, std::function<std::unique_ptr<I>()> make) {
    services().registerBackend<I>(std::move(name), std::move(make));
}

// The `services` command (each service, its backend and state). The engine calls it at start.
void registerServiceCommands();

} // namespace dangine
