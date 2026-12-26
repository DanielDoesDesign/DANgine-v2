#pragma once
// Entity: everything with a presence in the world, as a class. It is a handle: the entity's id
// (EntityId, registry.h) and the scene that holds it. What an entity has lives in the scene's Registry
// as components (has-a); kinds of entity that act or matter derive from it (is-a: Agent, agent.h).
// Copy it freely: it owns nothing, and its data stays where systems loop over it.
#include <dangine/components.h>
#include <dangine/registry.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

namespace dangine {

class Entity {
public:
    Entity() = default;
    Entity(Scene& scene, EntityId id) : scene_(&scene), id_(id) {}

    EntityId id() const { return id_; }
    Scene& scene() const { return *scene_; }
    bool valid() const { return scene_ && id_ != kNoEntity && scene_->registry.alive(id_); }
    explicit operator bool() const { return valid(); }

    // Every entity with a presence has one (made on first use when it is missing).
    Transform& transform() { return has<Transform>() ? *get<Transform>() : add<Transform>(); }

    // Its components: any type the Registry stores.
    template <class T> T* get() const { return scene_->registry.get<T>(id_); }
    template <class T> bool has() const { return scene_->registry.has<T>(id_); }
    template <class T> T& add(T component = {}) { return scene_->registry.add<T>(id_, std::move(component)); }
    template <class T> void remove() { scene_->registry.remove<T>(id_); }

    // Destroys it and its children (scene_node.h).
    void destroy() { scene_->registry.destroy(id_); }

    // Its place in the scene graph (scene_node.h, v1's SceneNode).
    bool attachChild(Entity child) { return dangine::attachChild(*scene_, id_, child.id_); }
    Entity detachChild(Entity child) { return {*scene_, dangine::detachChild(*scene_, id_, child.id_)}; }
    Entity parent() const { return {*scene_, parentOf(*scene_, id_)}; }
    const std::vector<EntityId>& children() const { return childrenOf(*scene_, id_); }
    glm::mat4 worldTransform() const { return dangine::worldTransform(*scene_, id_); }
    glm::vec3 worldPosition() const { return dangine::worldPosition(*scene_, id_); }
    unsigned category() const { return categoryOf(*scene_, id_); }
    void setCategory(unsigned category) { dangine::setCategory(*scene_, id_, category); }

    bool operator==(const Entity& o) const { return id_ == o.id_ && scene_ == o.scene_; }

protected:
    Scene* scene_ = nullptr;
    EntityId id_ = kNoEntity;
};

} // namespace dangine
