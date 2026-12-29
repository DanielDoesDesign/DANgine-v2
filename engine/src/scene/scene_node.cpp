#include <dangine/core_systems.h>
#include <dangine/entity.h>
#include <dangine/scene.h>
#include <dangine/scene_node.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace dangine {

namespace {
const std::vector<EntityId> kNone;

void printNode(const Scene& scene, EntityId e, int depth, std::string& out) {
    const Name* name = scene.registry.get<Name>(e);
    const Transform* t = scene.registry.get<Transform>(e);
    char line[160];
    std::snprintf(line, sizeof line, "%*s%u %s cat %u pos (%.2f, %.2f, %.2f)\n", depth * 2, "", e,
                  name && !name->kind.empty() ? name->kind.c_str() : "-", categoryOf(scene, e),
                  t ? t->position.x : 0.0f, t ? t->position.y : 0.0f, t ? t->position.z : 0.0f);
    out += line;
    for (EntityId c : childrenOf(scene, e)) printNode(scene, c, depth + 1, out);
}
} // namespace

bool attachChild(Scene& scene, EntityId parent, EntityId child) {
    Registry& reg = scene.registry;
    if (parent == child || !reg.alive(parent) || !reg.alive(child)) return false;
    for (EntityId up = parent; up != kNoEntity; up = parentOf(scene, up))
        if (up == child) return false; // the child is above the parent: a loop
    if (const EntityId old = parentOf(scene, child); old != kNoEntity) detachChild(scene, old, child);
    SceneNode& p = reg.has<SceneNode>(parent) ? *reg.get<SceneNode>(parent) : reg.add<SceneNode>(parent);
    p.children.push_back(child); // before the child's node is added: that may move p in the store
    SceneNode& c = reg.has<SceneNode>(child) ? *reg.get<SceneNode>(child) : reg.add<SceneNode>(child);
    c.parent = parent;
    reg.touch(); // the tree changed shape
    return true;
}

EntityId detachChild(Scene& scene, EntityId parent, EntityId child) {
    Registry& reg = scene.registry;
    SceneNode* c = reg.get<SceneNode>(child);
    SceneNode* p = reg.get<SceneNode>(parent);
    if (!c || !p || c->parent != parent) return kNoEntity;
    std::erase(p->children, child);
    c->parent = kNoEntity;
    reg.touch();
    return child;
}

EntityId parentOf(const Scene& scene, EntityId e) {
    const SceneNode* n = scene.registry.get<SceneNode>(e);
    return n ? n->parent : kNoEntity;
}

const std::vector<EntityId>& childrenOf(const Scene& scene, EntityId e) {
    const SceneNode* n = scene.registry.get<SceneNode>(e);
    return n ? n->children : kNone;
}

std::vector<EntityId> roots(const Scene& scene) {
    std::vector<EntityId> out;
    for (EntityId e : scene.registry.entities())
        if (parentOf(scene, e) == kNoEntity) out.push_back(e);
    return out;
}

glm::mat4 worldTransform(const Registry& reg, EntityId e) {
    glm::mat4 m(1.0f);
    for (EntityId node = e; node != kNoEntity;) {
        if (const Transform* t = reg.get<Transform>(node)) m = modelMatrix(*t) * m;
        const SceneNode* n = reg.get<SceneNode>(node);
        node = n ? n->parent : kNoEntity;
    }
    return m;
}

glm::mat4 worldTransform(const Scene& scene, EntityId e) { return worldTransform(scene.registry, e); }

Transform worldPose(const Registry& reg, EntityId e) {
    const SceneNode* n = reg.get<SceneNode>(e);
    if (!n || n->parent == kNoEntity) {
        const Transform* t = reg.get<Transform>(e);
        return t ? *t : Transform{};
    }
    return poseFromMatrix(worldTransform(reg, e));
}

Transform poseFromMatrix(const glm::mat4& m) {
    // modelMatrix is T * Ry(yaw) * Rx(pitch) * Rz(roll) * S: the scale is each column's length, then
    // R's third column is (sin y cos x, -sin x, cos y cos x) and its second row (cos x sin z, cos x cos z, .).
    Transform t;
    t.position = glm::vec3(m[3]);
    t.scale = {glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2]))};
    const glm::vec3 c0 = glm::vec3(m[0]) / t.scale.x, c1 = glm::vec3(m[1]) / t.scale.y, c2 = glm::vec3(m[2]) / t.scale.z;
    t.pitchDeg = glm::degrees(std::asin(std::clamp(-c2.y, -1.0f, 1.0f)));
    t.yawDeg = glm::degrees(std::atan2(c2.x, c2.z));
    t.rollDeg = glm::degrees(std::atan2(c0.y, c1.y));
    return t;
}

glm::vec3 worldPosition(const Scene& scene, EntityId e) { return glm::vec3(worldTransform(scene, e)[3]); }

unsigned categoryOf(const Scene& scene, EntityId e) {
    const SceneNode* n = scene.registry.get<SceneNode>(e);
    return n ? n->category : 0u;
}

void setCategory(Scene& scene, EntityId e, unsigned category) {
    Registry& reg = scene.registry;
    (reg.has<SceneNode>(e) ? *reg.get<SceneNode>(e) : reg.add<SceneNode>(e)).category = category;
}

void onCommand(Scene& scene, EntityId node, const NodeCommand& command, float dt) {
    if (command.category & categoryOf(scene, node)) command.action(Entity(scene, node), dt);
    const std::vector<EntityId> children = childrenOf(scene, node); // the action may reparent
    for (EntityId c : children) onCommand(scene, c, command, dt);
}

void onCommand(Scene& scene, const NodeCommand& command, float dt) {
    for (EntityId r : roots(scene)) onCommand(scene, r, command, dt);
}

std::string printSceneGraph(const Scene& scene) {
    std::string out;
    for (EntityId r : roots(scene)) printNode(scene, r, 0, out);
    return out;
}

} // namespace dangine
