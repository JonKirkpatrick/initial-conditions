#include "renderer/Model.h"

#define CGLTF_IMPLEMENTATION
#include "thirdparty/cgltf/cgltf.h"

#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>

namespace {

/// glTF colours are linear, but the lighting pass works directly in display (sRGB) values.
float linearToSrgb(float c)
{
    c = glm::clamp(c, 0.0f, 1.0f);
    return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

MaterialData convertMaterial(const cgltf_material* source)
{
    MaterialData m{};
    if (source == nullptr || !source->has_pbr_metallic_roughness)
    {
        return m;
    }

    const auto& pbr = source->pbr_metallic_roughness;
    m.albedoTint = { linearToSrgb(pbr.base_color_factor[0]),
                     linearToSrgb(pbr.base_color_factor[1]),
                     linearToSrgb(pbr.base_color_factor[2]),
                     pbr.base_color_factor[3] };
    m.roughness  = pbr.roughness_factor;
    m.metallic   = pbr.metallic_factor;
    return m;
}

const char* describe(cgltf_result result)
{
    switch (result)
    {
    case cgltf_result_file_not_found: return "file not found";
    case cgltf_result_unknown_format: return "not a glTF file";
    case cgltf_result_invalid_json:   return "invalid JSON";
    case cgltf_result_invalid_gltf:   return "invalid glTF";
    case cgltf_result_data_too_short: return "file is truncated";
    case cgltf_result_io_error:       return "could not read the file";
    default:                          return "could not be parsed";
    }
}

struct MeshBuilder
{
    std::vector<ModelVertex>   vertices;
    std::vector<std::uint32_t> indices;

    /// Appends one primitive, moved into model space. Returns an error message, or nullptr.
    const char* append(const cgltf_primitive& primitive, const glm::mat4& toModel, std::uint32_t material)
    {
        if (primitive.has_draco_mesh_compression)
            return "uses Draco compression; turn off Compression in the exporter";

        const cgltf_accessor* positions = cgltf_find_accessor(&primitive, cgltf_attribute_type_position, 0);
        const cgltf_accessor* normals   = cgltf_find_accessor(&primitive, cgltf_attribute_type_normal, 0);
        if (positions == nullptr || positions->type != cgltf_type_vec3)
            return "has a mesh without positions";

        const std::size_t count = positions->count;
        std::vector<glm::vec3> p(count), n(count);
        if (cgltf_accessor_unpack_floats(positions, glm::value_ptr(p[0]), count * 3) != count * 3)
            return "has unreadable positions";

        const bool hasNormals = normals != nullptr && normals->count == count && normals->type == cgltf_type_vec3
            && cgltf_accessor_unpack_floats(normals, glm::value_ptr(n[0]), count * 3) == count * 3;

        std::vector<std::uint32_t> source(primitive.indices != nullptr ? primitive.indices->count : count);
        for (std::size_t i = 0; i < source.size(); ++i)
        {
            source[i] = primitive.indices != nullptr
                ? static_cast<std::uint32_t>(cgltf_accessor_read_index(primitive.indices, i))
                : static_cast<std::uint32_t>(i);
            if (source[i] >= count) return "has an index out of range";
        }
        source.resize(source.size() / 3 * 3);

        // Mirrored objects turn their triangles inside out, so swap two corners to undo it
        const glm::mat3 linear(toModel);
        if (glm::determinant(linear) < 0.0f)
        {
            for (std::size_t i = 0; i < source.size(); i += 3) std::swap(source[i + 1], source[i + 2]);
        }
        const glm::mat3 normalMatrix = glm::transpose(glm::inverse(linear));
        for (auto& v : p) v = glm::vec3(toModel * glm::vec4(v, 1.0f));

        const auto base = static_cast<std::uint32_t>(vertices.size());
        if (hasNormals)
        {
            for (std::size_t i = 0; i < count; ++i)
                vertices.push_back({ p[i], glm::normalize(normalMatrix * n[i]), material });
            for (std::uint32_t i : source) indices.push_back(base + i);
            return nullptr;
        }

        // No normals in the file: shade each triangle flat
        for (std::size_t i = 0; i < source.size(); i += 3)
        {
            const glm::vec3 a = p[source[i]], b = p[source[i + 1]], c = p[source[i + 2]];
            const glm::vec3 cross  = glm::cross(b - a, c - a);
            const float     length = glm::length(cross);
            const glm::vec3 normal = length > 0.0f ? cross / length : glm::vec3(0.0f, 1.0f, 0.0f);
            for (const glm::vec3& corner : { a, b, c })
            {
                indices.push_back(static_cast<std::uint32_t>(vertices.size()));
                vertices.push_back({ corner, normal, material });
            }
        }
        return nullptr;
    }
};

} // namespace

Model::~Model()
{
    if (m_vbo != 0) glDeleteBuffers(1, &m_vbo);
    if (m_ebo != 0) glDeleteBuffers(1, &m_ebo);
}

bool Model::loadFromFile(const std::string& path, const MaterialResolver& resolveMaterial)
{
    const auto fail = [&](const char* reason)
    {
        std::cerr << "Could not load model " << path << ": " << reason << std::endl;
        return false;
    };

    const cgltf_options options{};
    cgltf_data* raw = nullptr;
    cgltf_result result = cgltf_parse_file(&options, path.c_str(), &raw);
    const std::unique_ptr<cgltf_data, decltype(&cgltf_free)> data(raw, &cgltf_free);

    if (result == cgltf_result_success) result = cgltf_load_buffers(&options, raw, path.c_str());
    if (result == cgltf_result_success) result = cgltf_validate(raw);
    if (result != cgltf_result_success) return fail(describe(result));

    const cgltf_scene* scene = raw->scene != nullptr ? raw->scene
                             : raw->scenes_count > 0 ? &raw->scenes[0] : nullptr;
    if (scene == nullptr) return fail("it contains no scene");

    MeshBuilder builder;
    const char* error = nullptr;

    const std::function<void(const cgltf_node&)> visit = [&](const cgltf_node& node)
    {
        if (node.mesh != nullptr)
        {
            glm::mat4 toModel(1.0f);
            cgltf_node_transform_world(&node, glm::value_ptr(toModel));

            for (std::size_t i = 0; i < node.mesh->primitives_count && error == nullptr; ++i)
            {
                const cgltf_primitive& primitive = node.mesh->primitives[i];
                if (primitive.type != cgltf_primitive_type_triangles) continue; // Loose edges and points

                const cgltf_material* material = primitive.material;
                const std::string name = material != nullptr && material->name != nullptr
                                       ? material->name : "ModelDefault";
                const int index = resolveMaterial(name, convertMaterial(material));
                error = index < 0 ? "the material table is full"
                                  : builder.append(primitive, toModel, static_cast<std::uint32_t>(index));
            }
        }
        for (std::size_t i = 0; i < node.children_count && error == nullptr; ++i) visit(*node.children[i]);
    };
    for (std::size_t i = 0; i < scene->nodes_count && error == nullptr; ++i) visit(*scene->nodes[i]);

    if (error != nullptr) return fail(error);
    if (builder.indices.empty()) return fail("it contains no triangles");

    if (m_vbo == 0) glGenBuffers(1, &m_vbo);
    if (m_ebo == 0) glGenBuffers(1, &m_ebo);

    // The index buffer binding belongs to the vertex array, so upload through GL_ARRAY_BUFFER
    glBindBuffer(GL_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ARRAY_BUFFER, builder.indices.size() * sizeof(std::uint32_t), builder.indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, builder.vertices.size() * sizeof(ModelVertex), builder.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    m_indexCount = static_cast<GLsizei>(builder.indices.size());

    std::cout << "Loaded model: " << path << " (" << builder.indices.size() / 3 << " triangles)" << std::endl;
    return true;
}

ModelBatch::ModelBatch(const Model& model)
    : m_indexCount(model.indexCount())
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_instanceBuffer);
    glBindVertexArray(m_vao);

    // Locations must match the Mesh and MeshShadow targets in shader_locations.json
    const auto at = [](std::size_t offset) { return reinterpret_cast<const void*>(offset); };

    glBindBuffer(GL_ARRAY_BUFFER, model.vertexBuffer());
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, normal)));
    glVertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(ModelVertex), at(offsetof(ModelVertex, material)));

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(ModelInstance), at(offsetof(ModelInstance, positionAndScale)));
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelInstance), at(offsetof(ModelInstance, rotation)));
    glVertexAttribDivisor(3, 1); // Advance once per copy, not once per vertex
    glVertexAttribDivisor(4, 1);

    for (GLuint location = 0; location <= 4; ++location) glEnableVertexAttribArray(location);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model.indexBuffer());

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelBatch::~ModelBatch()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_instanceBuffer);
}

void ModelBatch::setInstances(const std::vector<ModelInstance>& instances)
{
    m_instanceCount = static_cast<GLsizei>(instances.size());
    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, instances.size() * sizeof(ModelInstance), instances.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ModelBatch::draw() const
{
    if (m_instanceCount == 0) return;
    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr, m_instanceCount);
    glBindVertexArray(0);
}
