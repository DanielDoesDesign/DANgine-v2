#include <dangine/model.h>

#include "render/render_util.h"

#include <algorithm>
#include <map>
#include <sstream>

namespace dangine {

namespace {

// "a/b/c", "a//c", "a/b", "a" -> indices (1-based, negative = from the end; 0 = absent).
void parseCorner(const std::string& token, int& v, int& vt, int& vn) {
    v = vt = vn = 0;
    std::size_t a = token.find('/');
    v = std::stoi(token.substr(0, a));
    if (a == std::string::npos) return;
    std::size_t b = token.find('/', a + 1);
    const std::string t = token.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
    if (!t.empty()) vt = std::stoi(t);
    if (b != std::string::npos && b + 1 < token.size()) vn = std::stoi(token.substr(b + 1));
}

int resolve(int index, std::size_t count) { // to 0-based, -1 if missing/out of range
    const int i = index > 0 ? index - 1 : index < 0 ? static_cast<int>(count) + index : -1;
    return (i >= 0 && i < static_cast<int>(count)) ? i : -1;
}

struct Material {
    std::string texture;     // map_Kd
    glm::vec3 colour{1.0f};  // Kd
};

std::map<std::string, Material> parseMtl(const std::string& text, const std::string& baseDir) {
    std::map<std::string, Material> materials;
    std::istringstream in(text);
    std::string line, current;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        std::string key;
        ls >> key;
        if (key == "newmtl") {
            ls >> current;
        } else if (key == "map_Kd" && !current.empty()) {
            std::string file;
            std::getline(ls >> std::ws, file);
            while (!file.empty() && (file.back() == '\r' || file.back() == ' ')) file.pop_back();
            materials[current].texture = baseDir + file;
        } else if (key == "Kd" && !current.empty()) {
            glm::vec3 c(1.0f);
            if (ls >> c.r >> c.g >> c.b) materials[current].colour = c;
        }
    }
    return materials;
}

} // namespace

bool parseObjModel(const std::string& objText, const std::string& mtlText, const std::string& baseDir,
                   ObjModel& out, std::string& error) {
    const auto materials = parseMtl(mtlText, baseDir);
    std::vector<glm::vec3> positions, normals;
    std::vector<glm::vec2> uvs;
    std::map<std::string, std::size_t> partOf; // material -> index in parts
    std::vector<glm::vec4> partColour;         // per part: its vertices' colour
    ObjModel model;
    std::size_t current = 0;
    bool haveCurrent = false;

    const auto partFor = [&](const std::string& material) {
        auto it = partOf.find(material);
        if (it == partOf.end()) {
            ModelPart part;
            glm::vec4 colour(1.0f);
            if (auto m = materials.find(material); m != materials.end()) {
                part.texture = m->second.texture;
                if (part.texture.empty()) colour = glm::vec4(m->second.colour, 1.0f); // untextured: its Kd, as a .vox's palette
            }
            model.parts.push_back(std::move(part));
            partColour.push_back(colour);
            it = partOf.emplace(material, model.parts.size() - 1).first;
        }
        return it->second;
    };

    std::istringstream in(objText);
    std::string line;
    int lineNo = 0;
    try {
        while (std::getline(in, line)) {
            ++lineNo;
            std::istringstream ls(line);
            std::string key;
            ls >> key;
            if (key == "v") {
                glm::vec3 p;
                ls >> p.x >> p.y >> p.z;
                positions.push_back(p);
            } else if (key == "vt") {
                glm::vec2 t;
                ls >> t.x >> t.y;
                uvs.push_back({t.x, 1.0f - t.y}); // OBJ v = 0 is the bottom row
            } else if (key == "vn") {
                glm::vec3 n;
                ls >> n.x >> n.y >> n.z;
                normals.push_back(n);
            } else if (key == "o" || key == "g") {
                std::string name;
                ls >> name;
                model.objects.push_back({name});
            } else if (key == "usemtl") {
                std::string material;
                ls >> material;
                current = partFor(material);
                haveCurrent = true;
            } else if (key == "f") {
                if (!haveCurrent) {
                    current = partFor("");
                    haveCurrent = true;
                }
                std::vector<Vertex> corners;
                std::string token;
                while (ls >> token) {
                    int v, vt, vn;
                    parseCorner(token, v, vt, vn);
                    const int pi = resolve(v, positions.size());
                    if (pi < 0) {
                        error = "line " + std::to_string(lineNo) + ": bad vertex index";
                        return false;
                    }
                    Vertex vert{positions[pi], glm::vec3(0, 1, 0), glm::vec2(0.0f), partColour[current]};
                    if (const int ti = resolve(vt, uvs.size()); ti >= 0) vert.uv = uvs[ti];
                    if (const int ni = resolve(vn, normals.size()); ni >= 0) vert.normal = normals[ni];
                    corners.push_back(vert);
                }
                if (corners.size() < 3) {
                    error = "line " + std::to_string(lineNo) + ": face needs 3+ vertices";
                    return false;
                }
                if (model.objects.empty()) model.objects.push_back({});
                for (const Vertex& v : corners) {
                    model.objects.back().boundsMin = glm::min(model.objects.back().boundsMin, v.position);
                    model.objects.back().boundsMax = glm::max(model.objects.back().boundsMax, v.position);
                }
                MeshData& mesh = model.parts[current].mesh;
                const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.insert(mesh.vertices.end(), corners.begin(), corners.end());
                for (std::uint32_t i = 1; i + 1 < corners.size(); ++i) { // fan
                    mesh.indices.insert(mesh.indices.end(), {base, base + i, base + i + 1});
                }
            }
        }
    } catch (const std::exception&) {
        error = "line " + std::to_string(lineNo) + ": could not parse";
        return false;
    }
    std::erase_if(model.parts, [](const ModelPart& p) { return p.mesh.indices.empty(); });
    std::erase_if(model.objects, [](const ObjObject& o) { return o.boundsMin.x > o.boundsMax.x; }); // no faces
    if (model.parts.empty()) {
        error = "no faces";
        return false;
    }
    model.boundsMin = glm::vec3(1e30f);
    model.boundsMax = glm::vec3(-1e30f);
    for (const ModelPart& p : model.parts) {
        for (const Vertex& v : p.mesh.vertices) {
            model.boundsMin = glm::min(model.boundsMin, v.position);
            model.boundsMax = glm::max(model.boundsMax, v.position);
        }
    }
    out = std::move(model);
    return true;
}

bool loadObjModel(const std::string& relativePath, ObjModel& out, std::string& error) {
    bool ok = false;
    const std::string obj = readAssetFile(relativePath, &ok);
    if (!ok) {
        error = "cannot read " + relativePath;
        return false;
    }
    const std::size_t slash = relativePath.find_last_of("/\\");
    const std::string dir = slash == std::string::npos ? "" : relativePath.substr(0, slash + 1);
    std::string mtl;
    std::istringstream in(obj);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("mtllib", 0) == 0) {
            std::string file = line.substr(6);
            file.erase(0, file.find_first_not_of(' '));
            while (!file.empty() && (file.back() == '\r' || file.back() == ' ')) file.pop_back();
            mtl = readAssetFile(dir + file, &ok);
            break;
        }
    }
    return parseObjModel(obj, mtl, dir, out, error);
}

} // namespace dangine
