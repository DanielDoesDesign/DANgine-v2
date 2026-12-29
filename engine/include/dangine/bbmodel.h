#pragma once
// Blockbench rigs: loads a .bbmodel (Blockbench's own JSON project file) into a Rig: bones from the
// outliner's groups, the cubes and meshes of each bone as MeshData, the textures as RGBA pixels and
// every animation as a Clip (anim.h). Then poses it: one model matrix per bone.
//
//   dangine::Rig rig;
//   std::string error;
//   if (!dangine::loadBbmodel("assets/models/bb/knight.bbmodel", rig, error)) log::error("{}", error);
//   // upload each part: renderer.createMesh(part.mesh), textures[part.texture].rgba -> createTexture
//   dangine::ClipPlayer player;
//   player.play(rig.clips.find("walk"));
//   ...
//   player.update(dt, onEvent);
//   std::vector<glm::mat4> bones;
//   dangine::poseRig(rig, dangine::clipSampler(rig, player), bones);
//   for (const auto& part : rig.parts) renderer.world().drawMesh(mesh, tex, entityMatrix * partMatrix(bones, part));
//
// Units and conventions follow the OBJ export of the same model (known good): metres (16 Blockbench
// units per metre), +Y up, Blockbench's north = -Z, UV v = 0 at the image's top row. Rotations are
// Euler degrees applied as Blockbench does (eulerRotation in anim.h). Animation keyframes are read as
// Blockbench displays them in the free / generic formats: position offsets added to the bone's
// pivot (in its parent's frame), rotation degrees added to the bone's rest rotation, scale multiplied.
//
// Clip events come from the animation's effects animator (see ClipEvent in anim.h). Molang
// expressions in keyframes are not evaluated: a value that is not a plain number reads as 0.
//
// An animation library is a .bbmodel used only for its animations (loadBbmodelClips): its clips name
// bones, and any rig with bones of the same names can play them.
#include <dangine/anim.h>
#include <dangine/renderer.h>

#include <glm/mat4x4.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace dangine {

// One group of the outliner.
struct RigBone {
    std::string name;
    std::string uuid;
    int parent = -1;           // index into Rig::bones (always lower than this bone's), -1 for a root
    glm::vec3 pivot{0.0f};     // the group's origin, model space, metres
    glm::vec3 rotation{0.0f};  // rest rotation, Euler degrees
};

// The geometry of one bone that uses one texture. Vertices are in the bone's frame (relative to
// its pivot, before its rest rotation), so a bone matrix from poseRig places them.
struct RigPart {
    int bone = -1;    // index into Rig::bones; -1: not in any group (model space, no bone matrix)
    int texture = -1; // index into Rig::textures; -1: untextured
    MeshData mesh;
};

// A texture of the model, decoded to RGBA8, top row first.
struct RigTexture {
    std::string name;
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};

struct Rig {
    std::string name;
    std::vector<RigBone> bones; // parents before their children
    std::vector<RigPart> parts;
    std::vector<RigTexture> textures;
    ClipLibrary clips;          // every animation of the file
    glm::vec3 boundsMin{0.0f}, boundsMax{0.0f}; // rest pose, model space, metres

    int findBone(std::string_view name) const; // index, -1 if none
};

// Parses a .bbmodel's text. `baseDir` (with a trailing '/') is prefixed to texture paths for
// textures that are not embedded (embedded data:image/png;base64 sources need no file).
bool parseBbmodel(const std::string& json, const std::string& baseDir, Rig& out, std::string& error);
// Loads `relativePath` (next to the executable).
bool loadBbmodel(const std::string& relativePath, Rig& out, std::string& error);

// Only the animations of a .bbmodel (an animation library): clips target bones by name.
bool parseBbmodelClips(const std::string& json, ClipLibrary& out, std::string& error);
bool loadBbmodelClips(const std::string& relativePath, ClipLibrary& out, std::string& error);

// The animated offset of bone `index` (identity BoneTRS for the rest pose).
using BoneSampler = std::function<BoneTRS(int bone)>;

// Model matrices of every bone: parent chain, pivot, rest rotation plus the sampled offsets.
// An empty sampler gives the rest pose. `out` is resized to rig.bones.size().
void poseRig(const Rig& rig, const BoneSampler& sample, std::vector<glm::mat4>& out);
// A sampler that reads `player`'s clip by bone name (the player must outlive the sampler).
BoneSampler clipSampler(const Rig& rig, const ClipPlayer& player);
// The matrix to draw `part` with (identity for a part with no bone).
glm::mat4 partMatrix(const std::vector<glm::mat4>& pose, const RigPart& part);

} // namespace dangine
