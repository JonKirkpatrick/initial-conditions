#include "renderer/Model.h"
#include "environment/ConvexOutline.h"

#define CGLTF_IMPLEMENTATION
#include "thirdparty/cgltf/cgltf.h"

#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <string_view>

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

/// 1 for "mid_", 2 for "far_", 3 for "tiny_", and 0 for everything else.
int levelOf(const cgltf_node& node)
{
    const std::string_view name(node.name != nullptr ? node.name : "");
    return name.starts_with("mid_") ? 1 : name.starts_with("far_") ? 2 : name.starts_with("tiny_") ? 3 : 0;
}

bool startsWith(const cgltf_node& node, std::string_view prefix)
{
    if (node.name == nullptr) return false;
    const std::string_view name(node.name);
    return name.size() >= prefix.size()
        && std::equal(prefix.begin(), prefix.end(), name.begin(),
                      [](char a, char b) { return a == std::tolower(static_cast<unsigned char>(b)); });
}

/// Something to stand on, in its true shape.
bool isHull(const cgltf_node& node) { return startsWith(node, "hull_"); }

bool isCollider(const cgltf_node& node) { return startsWith(node, "col_") || isHull(node); }

/// Leaves out sides so thin that nobody could tell which way they face. Their neighbours fill the gap.
void dropSlivers(std::vector<glm::vec3>& hull)
{
    constexpr float THIN = 0.01f; // Metres
    std::vector<glm::vec3> kept;
    for (std::size_t i = 0; i + 2 < hull.size(); i += 3)
    {
        const glm::vec3 &a = hull[i], &b = hull[i + 1], &c = hull[i + 2];
        const float longest = std::max({ glm::distance(a, b), glm::distance(b, c), glm::distance(c, a) });
        if (glm::length(glm::cross(b - a, c - a)) > THIN * longest) kept.insert(kept.end(), { a, b, c });
    }
    hull = std::move(kept);
}

/// Whether no corner sticks out in front of any side.
bool isConvex(const std::vector<glm::vec3>& hull)
{
    constexpr float SLACK = 0.01f; // Metres
    for (std::size_t i = 0; i + 2 < hull.size(); i += 3)
    {
        const glm::vec3 across = glm::cross(hull[i + 1] - hull[i], hull[i + 2] - hull[i]);
        const glm::vec3 normal = glm::normalize(across);
        for (const glm::vec3& p : hull)
            if (glm::dot(p - hull[i], normal) > SLACK) return false;
    }
    return true;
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
    std::vector<ModelCollider> colliders;
    std::vector<ModelNode>     nodes;
    std::vector<std::uint32_t> simpler[LEVELS - 1];
    for (std::vector<ModelNode>& of : m_simplerNodes) of.clear();
    const char* error = nullptr;

    const std::function<void(const cgltf_node&)> visit = [&](const cgltf_node& node)
    {
        glm::mat4 toModel(1.0f);
        cgltf_node_transform_world(&node, glm::value_ptr(toModel));
        const bool collider   = isCollider(node);
        const auto firstIndex = static_cast<GLsizei>(builder.indices.size());

        if (node.mesh != nullptr)
        {
            MeshBuilder shape;

            for (std::size_t i = 0; i < node.mesh->primitives_count && error == nullptr; ++i)
            {
                const cgltf_primitive& primitive = node.mesh->primitives[i];
                if (primitive.type != cgltf_primitive_type_triangles) continue; // Loose edges and points

                if (collider)
                {
                    error = shape.append(primitive, toModel, 0);
                    continue;
                }

                const cgltf_material* material = primitive.material;
                const std::string name = material != nullptr && material->name != nullptr
                                       ? material->name : "ModelDefault";
                const int index = resolveMaterial(name, convertMaterial(material));
                error = index < 0 ? "the material table is full"
                                  : builder.append(primitive, toModel, static_cast<std::uint32_t>(index));
            }

            if (collider && !shape.vertices.empty())
            {
                ModelCollider result;
                result.bottom = result.top = shape.vertices.front().position.y;
                std::vector<glm::vec2> points;
                for (const ModelVertex& v : shape.vertices)
                {
                    points.emplace_back(v.position.x, v.position.z);
                    result.bottom = std::min(result.bottom, v.position.y);
                    result.top    = std::max(result.top, v.position.y);
                }
                result.outline = convexOutline(std::move(points));
                if (isHull(node))
                {
                    for (const std::uint32_t i : shape.indices) result.hull.push_back(shape.vertices[i].position);
                    dropSlivers(result.hull);
                    if (!isConvex(result.hull))
                    {
                        result.hull.clear();
                        std::cerr << path << ": " << node.name << " has hollows, so nothing can stand on it" << std::endl;
                    }
                }
                if (result.outline.size() >= 3) colliders.push_back(std::move(result));
                else std::cerr << path << ": ignored collision shape " << node.name
                               << ", which has no width seen from above" << std::endl;
            }
        }
        if (const int level = levelOf(node); level > 0)
        {
            const auto from = builder.indices.begin() + firstIndex;
            const std::string_view name(node.name);
            m_simplerNodes[level - 1].push_back({ std::string(name.substr(name.find('_') + 1)), glm::vec3(toModel[3]),
                                                  static_cast<GLsizei>(simpler[level - 1].size()),
                                                  static_cast<GLsizei>(builder.indices.size()) - firstIndex, false });
            simpler[level - 1].insert(simpler[level - 1].end(), from, builder.indices.end());
            builder.indices.erase(from, builder.indices.end());
        }
        else if (!collider)
        {
            nodes.push_back({ node.name != nullptr ? node.name : "", glm::vec3(toModel[3]), firstIndex,
                              static_cast<GLsizei>(builder.indices.size()) - firstIndex,
                              node.name != nullptr && std::string_view(node.name).starts_with("Glass") });
        }
        for (std::size_t i = 0; i < node.children_count && error == nullptr; ++i) visit(*node.children[i]);
    };
    for (std::size_t i = 0; i < scene->nodes_count && error == nullptr; ++i) visit(*scene->nodes[i]);

    if (error != nullptr) return fail(error);
    if (builder.indices.empty()) return fail("it contains no triangles");

    const std::size_t visibleIndices = builder.indices.size();
    measure(builder.vertices, builder.indices);

    for (int i = 0; i < LEVELS - 1; ++i)
    {
        m_simpler[i] = { static_cast<GLsizei>(builder.indices.size()), static_cast<GLsizei>(simpler[i].size()) };
        for (ModelNode& node : m_simplerNodes[i]) node.firstIndex += m_simpler[i].first;
        builder.indices.insert(builder.indices.end(), simpler[i].begin(), simpler[i].end());
    }

    // Append the sides of each collision shape, so they can be drawn for debugging
    const std::size_t firstOfColliders = builder.indices.size();
    if (!colliders.empty())
    {
        MaterialData marker{};
        marker.albedoTint = { 4.0f, 0.0f, 4.0f, 1.0f }; // Over-bright, to show up in shadow
        const int material = std::max(0, resolveMaterial("ColliderMarker", marker));

        for (const ModelCollider& c : colliders)
        {
            for (std::size_t i = 0; i < c.outline.size(); ++i)
            {
                const glm::vec2 a = c.outline[i], b = c.outline[(i + 1) % c.outline.size()];
                const glm::vec2 outward = glm::normalize(glm::vec2(b.y - a.y, a.x - b.x));
                const auto base = static_cast<std::uint32_t>(builder.vertices.size());
                for (const glm::vec3& p : { glm::vec3(a.x, c.bottom, a.y), glm::vec3(a.x, c.top, a.y),
                                            glm::vec3(b.x, c.top, b.y), glm::vec3(b.x, c.bottom, b.y) })
                {
                    builder.vertices.push_back({ p, glm::vec3(outward.x, 0.0f, outward.y),
                                                 static_cast<std::uint32_t>(material) });
                }
                for (std::uint32_t corner : { 0u, 1u, 2u, 0u, 2u, 3u }) builder.indices.push_back(base + corner);
            }
        }
    }

    upload(builder.vertices, builder.indices);
    m_indexCount = static_cast<GLsizei>(visibleIndices);
    m_colliderIndexCount = static_cast<GLsizei>(builder.indices.size() - firstOfColliders);
    m_firstColliderIndex = static_cast<GLsizei>(firstOfColliders);
    m_colliders = std::move(colliders);
    m_nodes     = std::move(nodes);

    std::cout << "Loaded model: " << path << " (" << visibleIndices / 3 << " triangles, "
              << m_colliders.size() << " collision shapes)" << std::endl;
    return true;
}

void Model::build(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices)
{
    measure(vertices, indices);
    upload(vertices, indices);
    m_indexCount = m_firstColliderIndex = static_cast<GLsizei>(indices.size());
    m_colliderIndexCount = 0;
    for (IndexRange& range : m_simpler) range = { m_indexCount, 0 };
    for (std::vector<ModelNode>& of : m_simplerNodes) of.clear();
    m_colliders.clear();
    m_nodes.clear();
}

void Model::measure(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices)
{
    m_radius = m_height = 0.0f;
    for (const std::uint32_t i : indices)
    {
        const glm::vec3& p = vertices[i].position;
        m_radius = std::max(m_radius, glm::length(glm::vec2(p.x, p.z)));
        m_height = std::max(m_height, p.y);
    }
}

void Model::upload(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices)
{
    if (m_vbo == 0) glGenBuffers(1, &m_vbo);
    if (m_ebo == 0) glGenBuffers(1, &m_ebo);

    // The index buffer binding belongs to the vertex array, so upload through GL_ARRAY_BUFFER
    glBindBuffer(GL_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ARRAY_BUFFER, indices.size() * sizeof(std::uint32_t), indices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(ModelVertex), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Model::IndexRange Model::level(int level) const
{
    for (; level > 0; --level)
        if (m_simpler[level - 1].count > 0) return m_simpler[level - 1];
    return { 0, m_indexCount };
}

Model::IndexRange Model::levelOfNode(std::size_t node, int level) const
{
    for (; level > 0; --level)
        for (const ModelNode& simpler : m_simplerNodes[level - 1])
            if (simpler.name == m_nodes[node].name) return { simpler.firstIndex, simpler.indexCount };
    return { m_nodes[node].firstIndex, m_nodes[node].indexCount };
}

/// Sets up the vertices of a model for the vertex array that is bound.
static void readVerticesOf(const Model& model)
{
    // Locations must match the Mesh and MeshShadow targets in shader_locations.json
    const auto at = [](std::size_t offset) { return reinterpret_cast<const void*>(offset); };

    glBindBuffer(GL_ARRAY_BUFFER, model.vertexBuffer());
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, normal)));
    glVertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(ModelVertex), at(offsetof(ModelVertex, material)));
    for (GLuint location = 0; location <= 2; ++location) glEnableVertexAttribArray(location);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model.indexBuffer());
}

/// Sets where the bound vertex array reads its copies from.
static void readPlacesFrom(GLuint buffer, std::size_t first)
{
    const auto at = [first](std::size_t offset) { return reinterpret_cast<const void*>(first * sizeof(ModelInstance) + offset); };
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, sizeof(ModelInstance), at(offsetof(ModelInstance, positionAndScale)));
    glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, sizeof(ModelInstance), at(offsetof(ModelInstance, rotation)));
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(ModelInstance), at(offsetof(ModelInstance, stretchAndRise)));
}

static void enablePlaces()
{
    for (GLuint location = 3; location <= 5; ++location)
    {
        glVertexAttribDivisor(location, 1); // Advance once per copy, not once per vertex
        glEnableVertexAttribArray(location);
    }
}

ModelLevels::ModelLevels(const Model& model)
    : m_model(model)
{
    glGenVertexArrays(1, &m_vao);
    glBindVertexArray(m_vao);
    readVerticesOf(model);
    enablePlaces();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelLevels::~ModelLevels()
{
    glDeleteVertexArrays(1, &m_vao);
}

void ModelLevels::draw(int level, GLuint instances, std::size_t first, GLsizei count) const
{
    const Model::IndexRange range = m_model.level(level);
    glBindVertexArray(m_vao);
    readPlacesFrom(instances, first); // OpenGL 4.1 cannot start from a later copy by itself
    glDrawElementsInstanced(GL_TRIANGLES, range.count, GL_UNSIGNED_INT,
                            reinterpret_cast<const void*>(static_cast<std::size_t>(range.first) * sizeof(std::uint32_t)), count);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelParts::ModelParts(const Model& model)
    : m_model(model)
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_placeBuffer);
    glBindVertexArray(m_vao);
    readVerticesOf(model);
    enablePlaces();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelParts::~ModelParts()
{
    glDeleteBuffers(1, &m_placeBuffer);
    glDeleteVertexArrays(1, &m_vao);
}

void ModelParts::draw(const std::vector<ModelInstance>& places, bool glass) const
{
    if (places.empty()) return;

    // From a buffer, as for all other models. With glVertexAttrib4fv instead, macOS draws nothing with mesh.vert
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_placeBuffer);
    glBufferData(GL_ARRAY_BUFFER, places.size() * sizeof(ModelInstance), places.data(), GL_STREAM_DRAW);
    for (std::size_t i = 0; i < std::min(places.size(), m_model.nodes().size()); ++i)
    {
        const ModelNode& node = m_model.nodes()[i];
        if (node.indexCount == 0 || node.isGlass != glass) continue;

        readPlacesFrom(m_placeBuffer, i);
        glDrawElementsInstanced(GL_TRIANGLES, node.indexCount, GL_UNSIGNED_INT,
                                reinterpret_cast<const void*>(static_cast<std::size_t>(node.firstIndex) * sizeof(std::uint32_t)), 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelHerd::ModelHerd(const Model& model)
    : m_model(model)
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_placeBuffer);
    glBindVertexArray(m_vao);
    readVerticesOf(model);
    enablePlaces();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelHerd::~ModelHerd()
{
    glDeleteBuffers(1, &m_placeBuffer);
    glDeleteVertexArrays(1, &m_vao);
}

void ModelHerd::setPlaces(const std::vector<ModelInstance>& places)
{
    m_copies = static_cast<int>(places.size() / std::max<std::size_t>(m_model.nodes().size(), 1));
    if (m_copies == 0) return;
    glBindBuffer(GL_ARRAY_BUFFER, m_placeBuffer);
    glBufferData(GL_ARRAY_BUFFER, places.size() * sizeof(ModelInstance), places.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ModelHerd::draw(int level, int first, int count) const
{
    count = std::min(count, m_copies - first);
    if (count <= 0) return;
    glBindVertexArray(m_vao);
    for (std::size_t i = 0; i < m_model.nodes().size(); ++i)
    {
        const Model::IndexRange range = m_model.levelOfNode(i, level);
        if (range.count == 0) continue;
        readPlacesFrom(m_placeBuffer, i * m_copies + first);
        glDrawElementsInstanced(GL_TRIANGLES, range.count, GL_UNSIGNED_INT,
                                reinterpret_cast<const void*>(static_cast<std::size_t>(range.first) * sizeof(std::uint32_t)), count);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

ModelBatch::ModelBatch(const Model& model)
    : m_indexCount(model.indexCount())
    , m_colliderIndexCount(model.colliderIndexCount())
    , m_firstColliderIndex(model.firstColliderIndex())
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_instanceBuffer);
    glBindVertexArray(m_vao);
    readVerticesOf(model);

    readPlacesFrom(m_instanceBuffer, 0);
    enablePlaces();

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

void ModelBatch::drawColliders() const
{
    if (m_instanceCount == 0 || m_colliderIndexCount == 0) return;
    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_colliderIndexCount, GL_UNSIGNED_INT,
                            reinterpret_cast<const void*>(m_firstColliderIndex * sizeof(std::uint32_t)), m_instanceCount);
    glBindVertexArray(0);
}
