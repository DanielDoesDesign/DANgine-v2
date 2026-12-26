#include <dangine/gltf_model.h>

#include "render/render_util.h"

#include <glm/gtc/type_ptr.hpp>
#include <SDL3/SDL_filesystem.h>

#include <algorithm>
#include <map>
#include <memory>

#define CGLTF_IMPLEMENTATION
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wmissing-field-initializers"
#endif
#include <cgltf.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace dangine {

namespace {

using Data = std::unique_ptr<cgltf_data, decltype(&cgltf_free)>;

std::string nameOr(const char* name, const std::string& fallback) {
    return name ? name : fallback;
}

const char* describe(cgltf_result r) {
    switch (r) {
    case cgltf_result_data_too_short:
    case cgltf_result_unknown_format:
    case cgltf_result_invalid_json:
    case cgltf_result_invalid_gltf:
        return "not a glTF file";
    case cgltf_result_file_not_found:
        return "a buffer file is missing";
    case cgltf_result_io_error:
        return "cannot read a buffer";
    case cgltf_result_out_of_memory:
        return "out of memory";
    case cgltf_result_legacy_gltf:
        return "glTF 1.0 is not supported";
    default:
        return "invalid glTF";
    }
}

// The object's extras as JSON; an empty object when it has none.
nlohmann::json parseExtras(const cgltf_extras& extras) {
    if (!extras.data)
        return nlohmann::json::object();
    return nlohmann::json::parse(extras.data, nullptr, false); // cgltf has checked that it parses
}

// One primitive, transformed by `world`, appended to `mesh`.
bool appendPrimitive(const cgltf_primitive& prim, const glm::mat4& world, MeshData& mesh,
                     std::string& error) {
    const cgltf_accessor *position = nullptr, *normal = nullptr, *uv = nullptr, *color = nullptr;
    for (cgltf_size i = 0; i < prim.attributes_count; ++i) {
        const cgltf_attribute& a = prim.attributes[i];
        if (a.type == cgltf_attribute_type_position)
            position = a.data;
        else if (a.type == cgltf_attribute_type_normal)
            normal = a.data;
        else if (a.type == cgltf_attribute_type_texcoord && a.index == 0)
            uv = a.data;
        else if (a.type == cgltf_attribute_type_color && a.index == 0)
            color = a.data;
    }
    if (!position) {
        error = "a primitive has no positions";
        return false;
    }
    const glm::mat3 normalMatrix = glm::transpose(glm::inverse(glm::mat3(world)));
    const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
    const cgltf_size colorComponents = color ? cgltf_num_components(color->type) : 0;
    for (cgltf_size i = 0; i < position->count; ++i) {
        Vertex v{glm::vec3(0.0f), glm::vec3(0, 1, 0), glm::vec2(0.0f), glm::vec4(1.0f)};
        cgltf_accessor_read_float(position, i, glm::value_ptr(v.position), 3);
        v.position = glm::vec3(world * glm::vec4(v.position, 1.0f));
        if (normal) {
            cgltf_accessor_read_float(normal, i, glm::value_ptr(v.normal), 3);
            v.normal = glm::normalize(normalMatrix * v.normal);
        }
        if (uv)
            cgltf_accessor_read_float(uv, i, glm::value_ptr(v.uv), 2);
        if (color)
            cgltf_accessor_read_float(color, i, glm::value_ptr(v.color), colorComponents);
        mesh.vertices.push_back(v);
    }
    const cgltf_size count = prim.indices ? prim.indices->count : position->count;
    const bool mirrored = glm::determinant(glm::mat3(world)) < 0.0f; // keep front faces counter-clockwise
    for (cgltf_size i = 0; i + 2 < count; i += 3) {
        std::uint32_t tri[3];
        for (int k = 0; k < 3; ++k) {
            const cgltf_size index = prim.indices ? cgltf_accessor_read_index(prim.indices, i + k) : i + k;
            if (index >= position->count) {
                error = "a primitive has an index out of range";
                return false;
            }
            tri[k] = base + static_cast<std::uint32_t>(index);
        }
        if (mirrored)
            std::swap(tri[1], tri[2]);
        mesh.indices.insert(mesh.indices.end(), {tri[0], tri[1], tri[2]});
    }
    return true;
}

} // namespace

int GltfModel::find(const std::string& nodeName) const {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        if (nodes[i].name == nodeName)
            return static_cast<int>(i);
    }
    return -1;
}

std::size_t GltfModel::triangleCount() const {
    std::size_t n = 0;
    for (const GltfNode& node : nodes) {
        for (const GltfPart& part : node.parts)
            n += part.mesh.indices.size() / 3;
    }
    return n;
}

bool parseGltfModel(const std::string& bytes, const std::string& path, GltfModel& out, std::string& error) {
    cgltf_options options{};
    cgltf_data* raw = nullptr;
    cgltf_result r = cgltf_parse(&options, bytes.data(), bytes.size(), &raw);
    if (r != cgltf_result_success) {
        error = describe(r);
        return false;
    }
    const Data data(raw, &cgltf_free);
    if (data->extensions_required_count > 0) {
        error = std::string("unsupported extension ") + data->extensions_required[0];
        return false;
    }
    r = cgltf_load_buffers(&options, data.get(), path.c_str());
    if (r == cgltf_result_success)
        r = cgltf_validate(data.get());
    if (r != cgltf_result_success) {
        error = describe(r);
        return false;
    }

    GltfModel model;
    model.meshCount = static_cast<int>(data->meshes_count);

    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const cgltf_image& img = data->images[i];
        GltfImage image{nameOr(img.name, "image " + std::to_string(i)), {}};
        if (!img.buffer_view || !img.buffer_view->buffer->data) {
            error = image.name + ": only embedded images are supported (export with textures embedded)";
            return false;
        }
        const auto* encoded =
            static_cast<const std::uint8_t*>(img.buffer_view->buffer->data) + img.buffer_view->offset;
        image.pixels = decodeImage(encoded, img.buffer_view->size);
        if (!image.pixels.valid()) {
            error = image.name + ": cannot decode (PNG, TGA or BMP only)";
            return false;
        }
        model.images.push_back(std::move(image));
    }

    for (cgltf_size i = 0; i < data->materials_count; ++i) {
        const cgltf_material& m = data->materials[i];
        GltfMaterial material{nameOr(m.name, "material " + std::to_string(i))};
        if (m.has_pbr_metallic_roughness) {
            const cgltf_pbr_metallic_roughness& pbr = m.pbr_metallic_roughness;
            material.baseColor = glm::make_vec4(pbr.base_color_factor);
            if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image) {
                material.image =
                    static_cast<int>(cgltf_image_index(data.get(), pbr.base_color_texture.texture->image));
            }
        }
        model.materials.push_back(std::move(material));
    }

    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        const cgltf_node& n = data->nodes[i];
        GltfNode node;
        node.name = nameOr(n.name, "");
        node.parent = n.parent ? static_cast<int>(cgltf_node_index(data.get(), n.parent)) : -1;
        for (cgltf_size c = 0; c < n.children_count; ++c) {
            node.children.push_back(static_cast<int>(cgltf_node_index(data.get(), n.children[c])));
        }
        cgltf_node_transform_local(&n, glm::value_ptr(node.local));
        cgltf_node_transform_world(&n, glm::value_ptr(node.world));
        node.extras = parseExtras(n.extras);
        if (n.mesh) {
            node.mesh = static_cast<int>(cgltf_mesh_index(data.get(), n.mesh));
            std::map<int, std::size_t> partOf; // material -> index in parts
            for (cgltf_size p = 0; p < n.mesh->primitives_count; ++p) {
                const cgltf_primitive& prim = n.mesh->primitives[p];
                if (prim.type != cgltf_primitive_type_triangles) {
                    error = node.name + ": only triangle primitives are supported";
                    return false;
                }
                const int material =
                    prim.material ? static_cast<int>(cgltf_material_index(data.get(), prim.material)) : -1;
                auto it = partOf.find(material);
                if (it == partOf.end()) {
                    node.parts.push_back({{}, material});
                    it = partOf.emplace(material, node.parts.size() - 1).first;
                }
                if (!appendPrimitive(prim, node.world, node.parts[it->second].mesh, error)) {
                    error = node.name + ": " + error;
                    return false;
                }
            }
            std::erase_if(node.parts, [](const GltfPart& part) { return part.mesh.indices.empty(); });
        }
        model.nodes.push_back(std::move(node));
    }

    if (model.triangleCount() == 0) {
        error = "no triangles";
        return false;
    }
    model.boundsMin = glm::vec3(1e30f);
    model.boundsMax = glm::vec3(-1e30f);
    for (const GltfNode& node : model.nodes) {
        for (const GltfPart& part : node.parts) {
            for (const Vertex& v : part.mesh.vertices) {
                model.boundsMin = glm::min(model.boundsMin, v.position);
                model.boundsMax = glm::max(model.boundsMax, v.position);
            }
        }
    }
    out = std::move(model);
    return true;
}

bool loadGltfModel(const std::string& relativePath, GltfModel& out, std::string& error) {
    bool ok = false;
    const std::string bytes = readAssetFile(relativePath, &ok);
    if (!ok) {
        error = "cannot read " + relativePath;
        return false;
    }
    const char* base = SDL_GetBasePath(); // as readAssetFile: a .gltf's buffers are found next to it
    return parseGltfModel(bytes, std::string(base ? base : "") + relativePath, out, error);
}

} // namespace dangine
