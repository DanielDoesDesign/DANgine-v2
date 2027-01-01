#pragma once
// Entity registry: composition, not inheritance. An entity is just an id; behaviour comes
// from which plain-struct components it has and which systems (free functions) run over them.
//
//   dangine::Registry reg;
//   auto e = reg.create();
//   reg.add<Transform>(e, {...});
//   reg.add<Sprite>(e, {...});
//   reg.each<Transform, Sprite>([](dangine::Entity e, Transform& t, Sprite& s) { ... });
//
// Components live in one dense store per type (contiguous, cache friendly). Iteration walks
// the first listed type's store and skips entities missing any of the others. Removing a
// component or destroying an entity during each() is safe: it is applied after the loop.
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdint>
#include <functional>
#include <memory>
#include <tuple>
#include <type_traits>
#include <typeindex>
#include <typeinfo>
#include <unordered_map>
#include <vector>

namespace dangine {

class Registry;

// An entity is just an id; 0 is never a live entity.
using EntityId = std::uint32_t;
inline constexpr EntityId kNoEntity = 0;

namespace detail {
// A small number per component type, given the first time the type is used: the registry finds a
// type's store by it (an index), not by hashing typeid (on Windows that hashes the type's name).
inline std::size_t nextComponentTypeId() {
    static std::atomic<std::size_t> next{0};
    return next++;
}
// Every type this program's code uses as a component: its C++ name (typeid), and adding and removing one
// without naming the type (tools). Each fills itself in before main() just by being compiled: a component
// no entity has had yet is in it too.
struct RecordedComponent {
    const char* name;
    void (*add)(Registry&, EntityId); // with its starting values; null when it has none
    void (*remove)(Registry&, EntityId);
};
inline std::vector<RecordedComponent>& recordedComponentTypes() {
    static std::vector<RecordedComponent> types;
    return types;
}
template <class T> void addStartingComponent(Registry& reg, EntityId e);
template <class T> void removeComponent(Registry& reg, EntityId e);
template <class T> bool recordComponentType() {
    RecordedComponent c{typeid(T).name(), nullptr, &removeComponent<T>};
    if constexpr (std::is_default_constructible_v<T>) c.add = &addStartingComponent<T>;
    recordedComponentTypes().push_back(c);
    return true;
}
template <class T> struct ComponentTypeRecord {
    static inline const bool recorded = recordComponentType<T>();
};
template <class T> std::size_t componentTypeId() {
    static_cast<void>(&ComponentTypeRecord<T>::recorded); // every registry call comes through here: using T records it
    static const std::size_t id = nextComponentTypeId();
    return id;
}
} // namespace detail

// An entity's place in the scene graph (DANgine v1's SceneNode, on entities; the functions are in
// scene_node.h). The parent owns its children: destroying it destroys them. Its Transform is local
// to the parent. Kept by attachChild / detachChild only; an entity without one is a root.
struct SceneNode {
    EntityId parent = kNoEntity;
    std::vector<EntityId> children;
    unsigned category = 0; // bit flags a NodeCommand matches (scene_node.h)
};

// All entities and their components. Not thread safe; systems run on the main thread.
class Registry {
public:
    // A new entity with no components.
    EntityId create() {
        const EntityId e = nextId_++;
        alive_.push_back(e);
        ++structure_;
        return e;
    }

    // Counts changes to what exists: entities created or destroyed, components added or removed,
    // parents changed (scene_node.h calls touch). A tool keeps its view of the scene (the editor's
    // scene tree) until this moves, instead of rebuilding it every frame. Edits to a component's
    // fields do not count.
    std::uint64_t structure() const { return structure_; }
    void touch() { ++structure_; }

    // Linear in the entity count: for checks and tools, not inner loops.
    bool alive(EntityId e) const { return std::find(alive_.begin(), alive_.end(), e) != alive_.end(); }
    const std::vector<EntityId>& entities() const { return alive_; }

    // Destroys now, or after the current each() if one is running; its scene-graph children with it.
    void destroy(EntityId e) {
        if (iterating_ > 0) {
            pendingDestroy_.push_back(e);
            return;
        }
        if (SceneNode* node = get<SceneNode>(e)) { // the parent owns its children
            const std::vector<EntityId> children = std::move(node->children);
            if (SceneNode* parent = node->parent != kNoEntity ? get<SceneNode>(node->parent) : nullptr)
                std::erase(parent->children, e);
            for (EntityId c : children) {
                if (SceneNode* child = get<SceneNode>(c)) child->parent = kNoEntity;
                destroy(c);
            }
        }
        for (auto& [type, store] : stores_) store->remove(e);
        std::erase(alive_, e);
        ++structure_;
    }

    // Adds (or replaces) component T on e and returns it.
    template <class T> T& add(EntityId e, T component = {}) {
        ++structure_;
        return store<T>().add(e, std::move(component));
    }
    // True if e has a T.
    template <class T> bool has(EntityId e) const {
        const Store<T>* s = findStore<T>();
        return s && s->index.contains(e);
    }
    // The entity's T, or nullptr. The pointer is valid until the next add/remove of a T.
    template <class T> T* get(EntityId e) {
        Store<T>* s = findStoreMut<T>();
        if (!s) return nullptr;
        auto it = s->index.find(e);
        return it == s->index.end() ? nullptr : &s->items[it->second];
    }
    template <class T> const T* get(EntityId e) const {
        const Store<T>* s = findStore<T>();
        if (!s) return nullptr;
        auto it = s->index.find(e);
        return it == s->index.end() ? nullptr : &s->items[it->second];
    }
    // Removes component T from e (applied after the loop during each()).
    template <class T> void remove(EntityId e) {
        if (iterating_ > 0) {
            pendingRemove_.push_back([this, e] { store<T>().remove(e); ++structure_; });
            return;
        }
        store<T>().remove(e);
        ++structure_;
    }
    // How many entities have a T.
    template <class T> std::size_t count() const {
        const Store<T>* s = findStore<T>();
        return s ? s->items.size() : 0;
    }

    // fn(Entity, First&, Rest&...) for every entity that has all the listed components.
    template <class First, class... Rest, class Fn> void each(Fn&& fn) {
        Store<First>* first = findStoreMut<First>();
        if (!first) return;
        ++iterating_;
        for (std::size_t i = 0; i < first->items.size(); ++i) {
            const EntityId e = first->owners[i];
            if constexpr (sizeof...(Rest) == 0) {
                fn(e, first->items[i]);
            } else {
                auto ptrs = std::make_tuple(get<Rest>(e)...);
                const bool all = std::apply([](auto*... p) { return ((p != nullptr) && ...); }, ptrs);
                if (all) std::apply([&](auto*... p) { fn(e, first->items[i], *p...); }, ptrs);
            }
        }
        if (--iterating_ == 0) flushPending();
    }

    // The C++ type of each component e has (typeid(T).name(): "struct squadfare::Mover"), in no
    // particular order. Every component, the game's too, with nothing to register: for tools (the
    // editor's inspector, scene_tree.h's componentTypes). Linear in the number of component types.
    std::vector<const char*> componentTypeNames(EntityId e) const {
        std::vector<const char*> out;
        for (const auto& [type, store] : stores_)
            if (store->contains(e)) out.push_back(type.name());
        return out;
    }

    // Drops every entity and component (a level unload).
    void clear() {
        byId_.clear();
        stores_.clear();
        alive_.clear();
        ++structure_;
    }

private:
    struct StoreBase {
        virtual ~StoreBase() = default; // type erasure for the store map only
        virtual void remove(EntityId e) = 0;
        virtual bool contains(EntityId e) const = 0;
    };
    template <class T> struct Store final : StoreBase {
        std::vector<T> items;
        std::vector<EntityId> owners;
        std::unordered_map<EntityId, std::size_t> index;

        T& add(EntityId e, T&& c) {
            if (auto it = index.find(e); it != index.end()) return items[it->second] = std::move(c);
            index[e] = items.size();
            items.push_back(std::move(c));
            owners.push_back(e);
            return items.back();
        }
        bool contains(EntityId e) const override { return index.contains(e); }
        void remove(EntityId e) override { // swap-and-pop keeps the store dense
            auto it = index.find(e);
            if (it == index.end()) return;
            const std::size_t i = it->second, last = items.size() - 1;
            if (i != last) {
                items[i] = std::move(items[last]);
                owners[i] = owners[last];
                index[owners[i]] = i;
            }
            items.pop_back();
            owners.pop_back();
            index.erase(e);
        }
    };

    template <class T> Store<T>& store() {
        if (Store<T>* s = findStoreMut<T>()) return *s;
        auto& slot = stores_[std::type_index(typeid(T))];
        if (!slot) slot = std::make_unique<Store<T>>();
        const std::size_t id = detail::componentTypeId<T>();
        if (id >= byId_.size()) byId_.resize(id + 1, nullptr);
        byId_[id] = slot.get();
        return static_cast<Store<T>&>(*slot);
    }
    template <class T> const Store<T>* findStore() const {
        const std::size_t id = detail::componentTypeId<T>();
        return id < byId_.size() ? static_cast<const Store<T>*>(byId_[id]) : nullptr;
    }
    template <class T> Store<T>* findStoreMut() {
        const std::size_t id = detail::componentTypeId<T>();
        return id < byId_.size() ? static_cast<Store<T>*>(byId_[id]) : nullptr;
    }
    void flushPending() {
        auto removes = std::move(pendingRemove_);
        for (auto& r : removes) r();
        auto destroys = std::move(pendingDestroy_);
        for (EntityId e : destroys) destroy(e);
    }

    std::unordered_map<std::type_index, std::unique_ptr<StoreBase>> stores_; // owns them (and names them, componentTypeNames)
    std::vector<StoreBase*> byId_; // detail::componentTypeId -> its store in stores_, or null
    std::vector<EntityId> alive_;
    std::vector<EntityId> pendingDestroy_;
    std::vector<std::function<void()>> pendingRemove_;
    EntityId nextId_ = 1;
    std::uint64_t structure_ = 1; // structure()
    int iterating_ = 0;
};

namespace detail {
template <class T> void addStartingComponent(Registry& reg, EntityId e) { reg.add<T>(e); }
template <class T> void removeComponent(Registry& reg, EntityId e) { reg.remove<T>(e); }
} // namespace detail

} // namespace dangine
