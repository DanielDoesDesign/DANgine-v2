// Blockbench .bbmodel loading (see bbmodel.h). Geometry and UVs follow Blockbench's own preview
// (three.js BoxGeometry corner order, face UV rotation) and its OBJ export; animation sampling
// follows BoneAnimator.interpolate (which keys choose step / linear / catmullrom / bezier).
#include <dangine/bbmodel.h>
#include <dangine/log.h>

#include "render/render_util.h"

#include <nlohmann/json.hpp>

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h> // implemented in render/texture_loader.cpp
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <map>
#include <sstream>
#include <type_traits>

namespace dangine {

namespace {

using json = nlohmann::json;

constexpr float kUnitsPerMetre = 16.0f;

// A number, or a string holding one ("12", "-3.5\n"); Molang and anything else read as 0.
float number(const json& v, float fallback = 0.0f) {
    if (v.is_number()) return v.get<float>();
    if (v.is_string()) {
        const std::string s = v.get<std::string>();
        const char* begin = s.c_str();
        char* end = nullptr;
        const float f = std::strtof(begin, &end);
        if (end == begin) return fallback;
        while (*end == ' ' || *end == '\n' || *end == '\r' || *end == '\t') ++end;
        return *end == '\0' ? f : fallback;
    }
    return fallback;
}

glm::vec3 vec3(const json& v, glm::vec3 fallback = glm::vec3(0.0f)) {
    if (!v.is_array() || v.size() < 3) return fallback;
    return {number(v[0]), number(v[1]), number(v[2])};
}

// obj[key] when obj is an object holding it with a usable type, else `fallback` (never throws).
template <class T>
T field(const json& obj, const char* key, T fallback) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) return fallback;
    if constexpr (std::is_same_v<T, json>) {
        return *it;
    } else {
        try {
            return it->get<T>();
        } catch (const std::exception&) {
            return fallback;
        }
    }
}

// obj[key] by reference (an empty array when missing), for documents whose nodes are kept by pointer.
const json& member(const json& obj, const char* key) {
    static const json empty = json::array();
    if (!obj.is_object()) return empty;
    const auto it = obj.find(key);
    return it == obj.end() ? empty : *it;
}

std::string str(const json& obj, const char* key) {
    const auto it = obj.find(key);
    return it != obj.end() && it->is_string() ? it->get<std::string>() : std::string();
}

std::vector<std::uint8_t> base64Decode(std::string_view text) {
    std::array<int, 256> value{};
    value.fill(-1);
    const char* alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (int i = 0; i < 64; ++i) value[static_cast<unsigned char>(alphabet[i])] = i;
    std::vector<std::uint8_t> out;
    out.reserve(text.size() * 3 / 4);
    int bits = 0, buffer = 0;
    for (const char c : text) {
        const int v = value[static_cast<unsigned char>(c)];
        if (v < 0) continue; // padding, whitespace
        buffer = (buffer << 6) | v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<std::uint8_t>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

bool decodeImage(const std::uint8_t* bytes, std::size_t size, RigTexture& tex) {
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes, static_cast<int>(size), &w, &h, &channels, 4);
    if (!pixels) return false;
    tex.width = w;
    tex.height = h;
    tex.rgba.assign(pixels, pixels + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(pixels);
    return true;
}

struct TextureInfo {
    std::string uuid, id;
    float uvWidth = 16.0f, uvHeight = 16.0f; // the UV space faces use for this texture
};

struct Context {
    Rig* rig = nullptr;
    std::vector<TextureInfo> textures;
    float uvWidth = 16.0f, uvHeight = 16.0f; // project resolution
    std::map<std::string, int> boneOfUuid;
    std::map<std::string, const json*> elementOfUuid;
    std::map<std::string, const json*> groupOfUuid; // format 5: groups listed apart from the outliner
    std::map<std::pair<int, int>, std::size_t> partOf; // (bone, texture) -> index in rig->parts
};

int textureIndex(const Context& ctx, const json& ref) {
    if (ref.is_number_integer()) {
        const int i = ref.get<int>();
        return i >= 0 && i < static_cast<int>(ctx.textures.size()) ? i : -1;
    }
    if (ref.is_string()) {
        const std::string s = ref.get<std::string>();
        for (std::size_t i = 0; i < ctx.textures.size(); ++i) {
            if (ctx.textures[i].uuid == s || ctx.textures[i].id == s) return static_cast<int>(i);
        }
    }
    return -1;
}

MeshData& partMesh(Context& ctx, int bone, int texture) {
    const auto key = std::make_pair(bone, texture);
    auto it = ctx.partOf.find(key);
    if (it == ctx.partOf.end()) {
        ctx.rig->parts.push_back(RigPart{bone, texture, {}});
        it = ctx.partOf.emplace(key, ctx.rig->parts.size() - 1).first;
    }
    return ctx.rig->parts[it->second].mesh;
}

glm::vec2 uvScale(const Context& ctx, int texture) {
    if (texture >= 0) return {1.0f / ctx.textures[texture].uvWidth, 1.0f / ctx.textures[texture].uvHeight};
    return {1.0f / ctx.uvWidth, 1.0f / ctx.uvHeight};
}

// Element space (Blockbench units, model space) -> the bone's frame in metres: turned about the
// element's origin, then relative to the bone's pivot.
struct ElementTransform {
    glm::quat rotation{1, 0, 0, 0};
    glm::vec3 origin{0.0f}, pivot{0.0f};
    glm::vec3 point(const glm::vec3& p) const { return (rotation * (p - origin) + origin - pivot) / kUnitsPerMetre; }
    glm::vec3 normal(const glm::vec3& n) const { return glm::normalize(rotation * n); }
};

void addCube(Context& ctx, const json& e, int bone, const ElementTransform& xf) {
    const float inflate = e.contains("inflate") ? number(e["inflate"]) : 0.0f;
    const glm::vec3 a = glm::min(vec3(field(e, "from", json())), vec3(field(e, "to", json()))) - inflate;
    const glm::vec3 b = glm::max(vec3(field(e, "from", json())), vec3(field(e, "to", json()))) + inflate;
    // Corners of each face as three.js BoxGeometry orders them: top-left, top-right, bottom-left,
    // bottom-right, seen from outside (Blockbench assigns face UVs in this order).
    struct FaceDef {
        const char* name;
        glm::vec3 normal;
        std::array<glm::vec3, 4> corners;
    };
    const FaceDef faces[] = {
        {"east", {1, 0, 0}, {{{b.x, b.y, b.z}, {b.x, b.y, a.z}, {b.x, a.y, b.z}, {b.x, a.y, a.z}}}},
        {"west", {-1, 0, 0}, {{{a.x, b.y, a.z}, {a.x, b.y, b.z}, {a.x, a.y, a.z}, {a.x, a.y, b.z}}}},
        {"up", {0, 1, 0}, {{{a.x, b.y, a.z}, {b.x, b.y, a.z}, {a.x, b.y, b.z}, {b.x, b.y, b.z}}}},
        {"down", {0, -1, 0}, {{{a.x, a.y, b.z}, {b.x, a.y, b.z}, {a.x, a.y, a.z}, {b.x, a.y, a.z}}}},
        {"south", {0, 0, 1}, {{{a.x, b.y, b.z}, {b.x, b.y, b.z}, {a.x, a.y, b.z}, {b.x, a.y, b.z}}}},
        {"north", {0, 0, -1}, {{{b.x, b.y, a.z}, {a.x, b.y, a.z}, {b.x, a.y, a.z}, {a.x, a.y, a.z}}}},
    };
    const json jfaces = field(e, "faces", json::object());
    for (const FaceDef& f : faces) {
        const auto it = jfaces.find(f.name);
        if (it == jfaces.end() || !it->is_object()) continue;
        const json& face = *it;
        const auto tex = face.find("texture");
        if (tex != face.end() && tex->is_null()) continue; // "transparent": Blockbench does not export it
        const int texture = tex != face.end() ? textureIndex(ctx, *tex) : -1;
        const glm::vec3 edgeU = f.corners[1] - f.corners[0], edgeV = f.corners[2] - f.corners[0];
        if (glm::length(glm::cross(edgeU, edgeV)) <= 0.0f) continue; // a flat cube's empty side
        const glm::vec2 s = uvScale(ctx, texture);
        glm::vec4 uv(0.0f);
        if (const auto u = face.find("uv"); u != face.end() && u->is_array() && u->size() >= 4) {
            uv = {number((*u)[0]), number((*u)[1]), number((*u)[2]), number((*u)[3])};
        }
        std::array<glm::vec2, 4> uvs = {glm::vec2(uv.x, uv.y) * s, glm::vec2(uv.z, uv.y) * s,
                                        glm::vec2(uv.x, uv.w) * s, glm::vec2(uv.z, uv.w) * s};
        for (int r = static_cast<int>(number(field(face, "rotation", json(0)))); r > 0; r -= 90) {
            const glm::vec2 first = uvs[0];
            uvs[0] = uvs[2];
            uvs[2] = uvs[3];
            uvs[3] = uvs[1];
            uvs[1] = first;
        }
        MeshData& mesh = partMesh(ctx, bone, texture);
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        const glm::vec3 n = xf.normal(f.normal);
        for (int i = 0; i < 4; ++i) mesh.vertices.push_back({xf.point(f.corners[i]), n, uvs[i], glm::vec4(1.0f)});
        mesh.indices.insert(mesh.indices.end(), {base, base + 2, base + 1, base + 1, base + 2, base + 3});
    }
}

// A quad's corners as a loop (Blockbench stores them in any order; see MeshFace.getSortedVertices).
std::vector<std::string> sortedQuad(const std::vector<std::string>& keys, const std::map<std::string, glm::vec3>& pos) {
    if (keys.size() != 4) return keys;
    const auto convexLoop = [&](const std::array<int, 4>& order) {
        glm::vec3 ref(0.0f);
        for (int i = 0; i < 4; ++i) {
            const glm::vec3& p0 = pos.at(keys[order[i]]);
            const glm::vec3& p1 = pos.at(keys[order[(i + 1) % 4]]);
            const glm::vec3& p2 = pos.at(keys[order[(i + 2) % 4]]);
            const glm::vec3 c = glm::cross(p1 - p0, p2 - p1);
            if (i == 0) ref = c;
            else if (glm::dot(c, ref) < 0.0f) return false;
        }
        return true;
    };
    for (const std::array<int, 4> order : {std::array<int, 4>{0, 1, 2, 3}, {0, 2, 1, 3}, {0, 1, 3, 2}}) {
        if (convexLoop(order)) return {keys[order[0]], keys[order[1]], keys[order[2]], keys[order[3]]};
    }
    return keys;
}

void addMesh(Context& ctx, const json& e, int bone, const ElementTransform& xf) {
    std::map<std::string, glm::vec3> pos; // relative to the element's origin
    const json vertices = field(e, "vertices", json::object()), faces = field(e, "faces", json::object());
    for (const auto& [key, v] : vertices.items()) pos[key] = vec3(v);
    for (const auto& [faceKey, face] : faces.items()) {
        std::vector<std::string> keys;
        for (const json& k : field(face, "vertices", json::array())) {
            if (k.is_string() && pos.count(k.get<std::string>())) keys.push_back(k.get<std::string>());
        }
        if (keys.size() < 3) continue;
        keys = sortedQuad(keys, pos);
        const auto tex = face.find("texture");
        if (tex != face.end() && tex->is_null()) continue;
        const int texture = tex != face.end() ? textureIndex(ctx, *tex) : -1;
        const glm::vec2 s = uvScale(ctx, texture);
        const json uv = field(face, "uv", json::object());
        std::vector<Vertex> corners;
        for (const std::string& k : keys) {
            const glm::vec3 p = pos[k] + xf.origin; // model space units, before the element's rotation
            glm::vec2 t(0.0f);
            if (const auto it = uv.find(k); it != uv.end() && it->is_array() && it->size() >= 2) {
                t = glm::vec2(number((*it)[0]), number((*it)[1])) * s;
            }
            corners.push_back({xf.point(p), glm::vec3(0, 1, 0), t, glm::vec4(1.0f)});
        }
        glm::vec3 n(0.0f); // Newell's normal of the polygon
        for (std::size_t i = 0; i < corners.size(); ++i) {
            n += glm::cross(corners[i].position, corners[(i + 1) % corners.size()].position);
        }
        n = glm::length(n) > 0.0f ? glm::normalize(n) : glm::vec3(0, 1, 0);
        for (Vertex& v : corners) v.normal = n;
        MeshData& mesh = partMesh(ctx, bone, texture);
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(), corners.begin(), corners.end());
        for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) {
            mesh.indices.insert(mesh.indices.end(), {base, base + i, base + i + 1});
        }
    }
}

void addElement(Context& ctx, const std::string& uuid, int bone) {
    const auto it = ctx.elementOfUuid.find(uuid);
    if (it == ctx.elementOfUuid.end()) return;
    const json& e = *it->second;
    if (!field(e, "export", true)) return;
    ElementTransform xf;
    xf.origin = vec3(field(e, "origin", json()));
    xf.rotation = eulerRotation(vec3(field(e, "rotation", json())));
    xf.pivot = bone >= 0 ? ctx.rig->bones[bone].pivot * kUnitsPerMetre : glm::vec3(0.0f);
    const std::string type = field(e, "type", std::string("cube"));
    if (type == "cube") addCube(ctx, e, bone, xf);
    else if (type == "mesh") addMesh(ctx, e, bone, xf);
    // locators, null objects, splines...: no geometry
}

void walkOutliner(Context& ctx, const json& items, int parent) {
    for (const json& item : items) {
        if (item.is_string()) {
            addElement(ctx, item.get<std::string>(), parent);
            continue;
        }
        if (!item.is_object()) continue;
        // A group: inline (older files) or by uuid into the top-level "groups" (format 5).
        const std::string uuid = str(item, "uuid");
        const json* group = &item;
        if (const auto g = ctx.groupOfUuid.find(uuid); g != ctx.groupOfUuid.end()) group = g->second;
        if (!field(*group, "export", true)) continue;
        RigBone bone;
        bone.name = str(*group, "name");
        bone.uuid = uuid;
        bone.parent = parent;
        bone.pivot = vec3(field(*group, "origin", json())) / kUnitsPerMetre;
        bone.rotation = vec3(field(*group, "rotation", json()));
        ctx.rig->bones.push_back(bone);
        const int index = static_cast<int>(ctx.rig->bones.size()) - 1;
        ctx.boneOfUuid[uuid] = index;
        walkOutliner(ctx, member(item, "children"), index);
    }
}

Ease keyEase(const std::string& interpolation) {
    Ease e = Ease::Linear;
    easeFromName(interpolation, e);
    return e;
}

// Blockbench's choice for the segment between two keys (BoneAnimator.interpolate).
Ease segmentEase(Ease before, Ease after) {
    if (before == Ease::Step) return Ease::Step;
    if (before == Ease::Linear && (after == Ease::Linear || after == Ease::Step)) return Ease::Linear;
    if (before == Ease::CatmullRom || after == Ease::CatmullRom) return Ease::CatmullRom;
    return Ease::Smooth; // bezier
}

void addEffectEvents(const json& keyframe, float time, std::vector<ClipEvent>& events) {
    const std::string channel = str(keyframe, "channel");
    for (const json& dp : field(keyframe, "data_points", json::array())) {
        if (!dp.is_object()) continue;
        if (channel == "timeline") {
            std::istringstream lines(str(dp, "script"));
            std::string line;
            while (std::getline(lines, line)) {
                const auto first = line.find_first_not_of(" \t\r");
                if (first == std::string::npos) continue;
                line = line.substr(first, line.find_last_not_of(" \t\r;") - first + 1);
                const auto space = line.find_first_of(" \t");
                ClipEvent ev{time, line.substr(0, space), ""};
                if (space != std::string::npos) {
                    const auto rest = line.find_first_not_of(" \t", space);
                    if (rest != std::string::npos) ev.data = line.substr(rest);
                }
                events.push_back(std::move(ev));
            }
        } else if (channel == "sound" || channel == "particle") {
            std::string data = str(dp, "effect");
            if (data.empty()) data = str(dp, "file");
            events.push_back({time, channel, data});
        }
    }
}

Clip parseAnimation(const json& a, const std::map<std::string, int>& boneOfUuid, const Rig* rig) {
    Clip clip;
    clip.name = str(a, "name");
    clip.duration = number(field(a, "length", json(0)));
    const std::string loop = str(a, "loop");
    clip.loop = loop == "loop" ? Loop::Loop : loop == "hold" ? Loop::Hold : Loop::Once;
    float lastKey = 0.0f;
    const json animators = field(a, "animators", json::object());
    for (const auto& [uuid, animator] : animators.items()) {
        if (!animator.is_object()) continue;
        const json keyframes = field(animator, "keyframes", json::array());
        const std::string type = field(animator, "type", std::string("bone"));
        if (type == "effect" || uuid == "effects") {
            for (const json& k : keyframes) {
                const float t = number(field(k, "time", json(0)));
                lastKey = std::max(lastKey, t);
                addEffectEvents(k, t, clip.events);
            }
            continue;
        }
        if (type != "bone") continue;
        std::string target = str(animator, "name");
        if (rig) {
            if (const auto b = boneOfUuid.find(uuid); b != boneOfUuid.end()) target = rig->bones[b->second].name;
        }
        if (target.empty()) continue;
        // Raw keys per channel: time, interpolation, one or two values (before / after the key).
        struct RawKey {
            float time;
            Ease ease;
            std::vector<glm::vec3> values;
        };
        std::map<std::string, std::vector<RawKey>> raw;
        for (const json& k : keyframes) {
            const std::string channel = str(k, "channel");
            if (channel != "position" && channel != "rotation" && channel != "scale") continue;
            RawKey key{number(field(k, "time", json(0))), keyEase(str(k, "interpolation")), {}};
            const float fallback = channel == "scale" ? 1.0f : 0.0f;
            for (const json& dp : field(k, "data_points", json::array())) {
                glm::vec3 v(number(field(dp, "x", json(fallback)), fallback), number(field(dp, "y", json(fallback)), fallback),
                            number(field(dp, "z", json(fallback)), fallback));
                if (channel == "position") v /= kUnitsPerMetre;
                key.values.push_back(v);
            }
            if (key.values.empty()) continue;
            lastKey = std::max(lastKey, key.time);
            raw[channel].push_back(std::move(key));
        }
        if (raw.empty()) continue;
        Channel& ch = clip.channel(target);
        for (auto& [channel, keys] : raw) {
            std::stable_sort(keys.begin(), keys.end(), [](const RawKey& x, const RawKey& y) { return x.time < y.time; });
            Vec3Track& track = channel == "position" ? ch.position : channel == "rotation" ? ch.rotation : ch.scale;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                const Ease e = i + 1 < keys.size() ? segmentEase(keys[i].ease, keys[i + 1].ease) : keys[i].ease;
                // Two data points: the value arriving at the key, then the one leaving it.
                track.keys.push_back({keys[i].time, keys[i].values.front(), e});
                if (keys[i].values.size() > 1) track.keys.push_back({keys[i].time, keys[i].values.back(), e});
            }
        }
    }
    if (clip.duration <= 0.0f) clip.duration = lastKey;
    std::stable_sort(clip.events.begin(), clip.events.end(),
                     [](const ClipEvent& x, const ClipEvent& y) { return x.time < y.time; });
    return clip;
}

void parseAnimations(const json& doc, const std::map<std::string, int>& boneOfUuid, const Rig* rig, ClipLibrary& out) {
    for (const json& a : member(doc, "animations")) {
        if (a.is_object()) out.add(parseAnimation(a, boneOfUuid, rig));
    }
}

bool parseJson(const std::string& text, json& doc, std::string& error) {
    doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        error = "not a .bbmodel (JSON object expected)";
        return false;
    }
    return true;
}

std::string directoryOf(const std::string& path) {
    const std::size_t slash = path.find_last_of("/\\");
    return slash == std::string::npos ? "" : path.substr(0, slash + 1);
}

} // namespace

namespace {
bool parseBbmodelDoc(const std::string& text, const std::string& baseDir, Rig& out, std::string& error);
} // namespace

int Rig::findBone(std::string_view boneName) const {
    for (std::size_t i = 0; i < bones.size(); ++i) {
        if (bones[i].name == boneName) return static_cast<int>(i);
    }
    return -1;
}

bool parseBbmodel(const std::string& text, const std::string& baseDir, Rig& out, std::string& error) {
    try {
        return parseBbmodelDoc(text, baseDir, out, error);
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
}

namespace {

bool parseBbmodelDoc(const std::string& text, const std::string& baseDir, Rig& out, std::string& error) {
    json doc;
    if (!parseJson(text, doc, error)) return false;
    Rig rig;
    rig.name = str(doc, "name");
    Context ctx;
    ctx.rig = &rig;
    const json resolution = field(doc, "resolution", json::object());
    ctx.uvWidth = number(field(resolution, "width", json(16)), 16.0f);
    ctx.uvHeight = number(field(resolution, "height", json(16)), 16.0f);

    for (const json& t : member(doc, "textures")) {
        TextureInfo info{str(t, "uuid"), t.contains("id") ? (t["id"].is_string() ? t["id"].get<std::string>()
                                                                                 : t["id"].dump())
                                                          : std::string(),
                         number(field(t, "uv_width", json(ctx.uvWidth)), ctx.uvWidth),
                         number(field(t, "uv_height", json(ctx.uvHeight)), ctx.uvHeight)};
        if (info.uvWidth <= 0.0f) info.uvWidth = ctx.uvWidth;
        if (info.uvHeight <= 0.0f) info.uvHeight = ctx.uvHeight;
        ctx.textures.push_back(info);
        RigTexture tex;
        tex.name = str(t, "name");
        const std::string source = str(t, "source");
        bool ok = false;
        if (const auto comma = source.find(','); source.rfind("data:", 0) == 0 && comma != std::string::npos) {
            const auto bytes = base64Decode(std::string_view(source).substr(comma + 1));
            ok = decodeImage(bytes.data(), bytes.size(), tex);
        } else if (!tex.name.empty()) {
            std::string relative = str(t, "relative_path");
            const std::string bytes = readAssetFile(baseDir + (relative.empty() ? tex.name : relative), &ok);
            ok = ok && decodeImage(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size(), tex);
        }
        if (!ok) log::warn("bbmodel {}: texture '{}' not loaded", rig.name, tex.name);
        rig.textures.push_back(std::move(tex));
    }

    for (const json& e : member(doc, "elements")) {
        if (e.is_object()) ctx.elementOfUuid[str(e, "uuid")] = &e;
    }
    for (const json& g : member(doc, "groups")) {
        if (g.is_object()) ctx.groupOfUuid[str(g, "uuid")] = &g;
    }
    walkOutliner(ctx, member(doc, "outliner"), -1);
    std::erase_if(rig.parts, [](const RigPart& p) { return p.mesh.indices.empty(); });
    parseAnimations(doc, ctx.boneOfUuid, &rig, rig.clips);

    std::vector<glm::mat4> pose;
    poseRig(rig, {}, pose);
    rig.boundsMin = glm::vec3(1e30f);
    rig.boundsMax = glm::vec3(-1e30f);
    for (const RigPart& p : rig.parts) {
        const glm::mat4 m = partMatrix(pose, p);
        for (const Vertex& v : p.mesh.vertices) {
            const glm::vec3 w = glm::vec3(m * glm::vec4(v.position, 1.0f));
            rig.boundsMin = glm::min(rig.boundsMin, w);
            rig.boundsMax = glm::max(rig.boundsMax, w);
        }
    }
    if (rig.parts.empty()) rig.boundsMin = rig.boundsMax = glm::vec3(0.0f);
    out = std::move(rig);
    return true;
}

} // namespace

bool loadBbmodel(const std::string& relativePath, Rig& out, std::string& error) {
    bool ok = false;
    const std::string text = readAssetFile(relativePath, &ok);
    if (!ok) {
        error = "cannot read " + relativePath;
        return false;
    }
    if (!parseBbmodel(text, directoryOf(relativePath), out, error)) {
        error = relativePath + ": " + error;
        return false;
    }
    return true;
}

bool parseBbmodelClips(const std::string& text, ClipLibrary& out, std::string& error) {
    json doc;
    if (!parseJson(text, doc, error)) return false;
    ClipLibrary lib;
    try {
        parseAnimations(doc, {}, nullptr, lib);
    } catch (const std::exception& e) {
        error = e.what();
        return false;
    }
    out = std::move(lib);
    return true;
}

bool loadBbmodelClips(const std::string& relativePath, ClipLibrary& out, std::string& error) {
    bool ok = false;
    const std::string text = readAssetFile(relativePath, &ok);
    if (!ok) {
        error = "cannot read " + relativePath;
        return false;
    }
    if (!parseBbmodelClips(text, out, error)) {
        error = relativePath + ": " + error;
        return false;
    }
    return true;
}

void poseRig(const Rig& rig, const BoneSampler& sample, std::vector<glm::mat4>& out) {
    out.resize(rig.bones.size());
    for (std::size_t i = 0; i < rig.bones.size(); ++i) {
        const RigBone& bone = rig.bones[i];
        const BoneTRS offset = sample ? sample(static_cast<int>(i)) : BoneTRS{};
        const glm::vec3 parentPivot = bone.parent >= 0 ? rig.bones[bone.parent].pivot : glm::vec3(0.0f);
        glm::mat4 local = glm::translate(glm::mat4(1.0f), bone.pivot - parentPivot + offset.position);
        local *= glm::mat4_cast(eulerRotation(bone.rotation + offset.rotation));
        local = glm::scale(local, offset.scale);
        out[i] = bone.parent >= 0 ? out[bone.parent] * local : local;
    }
}

BoneSampler clipSampler(const Rig& rig, const ClipPlayer& player) {
    return [&rig, &player](int bone) { return player.sample(rig.bones[bone].name); };
}

glm::mat4 partMatrix(const std::vector<glm::mat4>& pose, const RigPart& part) {
    return part.bone >= 0 && part.bone < static_cast<int>(pose.size()) ? pose[part.bone] : glm::mat4(1.0f);
}

} // namespace dangine
