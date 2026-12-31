/**
 * @file Model.h
 * @brief Static meshes loaded from Blender's glTF exports, and instanced drawing of them.
 */

#pragma once
#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "renderer/MaterialTable.h"

/**
 * @brief One mesh vertex. Member order must match the attributes set up in ModelBatch.
 */
struct ModelVertex {
    glm::vec3     position; ///< Metres, Y up, facing -Z.
    glm::vec3     normal;
    std::uint32_t material; ///< Index into the material table.
};
static_assert(sizeof(ModelVertex) == 28, "ModelVertex must be tightly packed");

/**
 * @brief Upright shape that blocks movement, in the model's own space.
 */
struct ModelCollider {
    std::vector<glm::vec2> outline; ///< Convex X and Z outline, wound so that (edge.y, -edge.x) points outwards.
    float bottom = 0.0f;            ///< Lowest Y.
    float top    = 0.0f;            ///< Highest Y.
    std::vector<glm::vec3> hull;    ///< For something to stand on, like a boulder: three corners for each side of its convex shape. Empty for an upright one.
};

/**
 * @brief One object of a model, which can be drawn apart from the others, or an empty that marks a place.
 */
struct ModelNode {
    std::string name;
    glm::vec3   origin;     ///< In the model's own space.
    GLsizei     firstIndex; ///< In the index buffer.
    GLsizei     indexCount; ///< 0 for an empty.
    bool        isGlass;    ///< Its name starts with "Glass". It is drawn by itself, after everything else.
};

/**
 * @brief Geometry of one .glb file, merged into a single vertex and index buffer.
 *
 * Every vertex carries its material index, so a model takes one draw call however many
 * materials it uses.
 */
class Model {
public:
    /// Returns the material table index for a named material, adding it if it is new.
    using MaterialResolver = std::function<int(const std::string& name, const MaterialData& data)>;

    Model() = default;
    ~Model();
    Model(const Model&) = delete;
    Model& operator=(const Model&) = delete;

    /**
     * @brief Loads a .glb or .gltf file and uploads its triangles.
     *
     * Reads every mesh in the default scene with its node transforms applied. Objects whose
     * names start with "col_" become collision shapes and are not drawn. Those that start with
     * "mid_", "far_" and "tiny_" are simpler versions of the whole model, for ModelLevels. Textures, skins and
     * animations are ignored for now.
     * @return `false`, after printing the reason, if the file cannot be used.
     */
    bool loadFromFile(const std::string& path, const MaterialResolver& resolveMaterial);

    /// Uploads triangles that were made in code. It has no nodes, collision shapes or simpler versions.
    void build(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices);

    GLuint  vertexBuffer() const { return m_vbo; }
    GLuint  indexBuffer()  const { return m_ebo; }
    GLsizei indexCount()   const { return m_indexCount; }

    /// Indices that draw the collision shapes; they follow all others in the buffer.
    GLsizei colliderIndexCount() const { return m_colliderIndexCount; }
    GLsizei firstColliderIndex() const { return m_firstColliderIndex; }

    /// Part of the index buffer.
    struct IndexRange {
        GLsizei first = 0;
        GLsizei count = 0;
    };
    static constexpr int LEVELS = 4; ///< All of it, its "mid_" objects, its "far_" ones, and its "tiny_" ones.

    /// What to draw at a level of detail. A model without that level gives the next more detailed one.
    IndexRange level(int level) const;

    float radius() const { return m_radius; } ///< How far it reaches sideways from its origin, in metres.
    float height() const { return m_height; } ///< How far it reaches up from its origin, in metres.

    const std::vector<ModelCollider>& colliders() const { return m_colliders; }
    const std::vector<ModelNode>&     nodes()     const { return m_nodes; } ///< Without the collision shapes and simpler versions.

    /// The simpler version of one of the nodes(), with the same name after its "mid_" and so on. Without one, the next more detailed one.
    IndexRange levelOfNode(std::size_t node, int level) const;

private:
    void measure(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices);
    void upload(const std::vector<ModelVertex>& vertices, const std::vector<std::uint32_t>& indices);

    GLuint  m_vbo = 0;
    GLuint  m_ebo = 0;
    GLsizei m_indexCount = 0;
    GLsizei m_colliderIndexCount = 0;
    GLsizei m_firstColliderIndex = 0;
    IndexRange m_simpler[LEVELS - 1];
    float   m_radius = 0.0f;
    float   m_height = 0.0f;
    std::vector<ModelCollider> m_colliders;
    std::vector<ModelNode>     m_nodes;
    std::vector<ModelNode>     m_simplerNodes[LEVELS - 1]; ///< With the names of those they stand for.
};

/**
 * @brief Placement of one copy of a model. Must match common/meshInstance.glsl.
 */
struct ModelInstance {
    glm::vec4 positionAndScale; ///< XYZ world position of the model's origin + W uniform scale.
    glm::vec4 rotation;         ///< Unit quaternion as XYZW.
    glm::vec4 stretchAndRise;   ///< X scale along the model's X axis + Y metres it rises per metre of that axis, before stretching + how far the wind bends it. The shaders leave W alone.

    static ModelInstance make(const glm::vec3& position, const glm::quat& rotation, float scale,
                              float stretch = 1.0f, float rise = 0.0f, float bends = 0.0f)
    {
        return { glm::vec4(position, scale), glm::vec4(rotation.x, rotation.y, rotation.z, rotation.w),
                 glm::vec4(stretch, rise, bends, 0.0f) };
    }
};
static_assert(sizeof(ModelInstance) == 48, "ModelInstance must be tightly packed");

/**
 * @brief Draws the objects of a model one by one, each in a place of its own. The model must outlive it.
 */
class ModelParts {
public:
    explicit ModelParts(const Model& model);
    ~ModelParts();
    ModelParts(const ModelParts&) = delete;
    ModelParts& operator=(const ModelParts&) = delete;

    /**
     * @brief Draws with the current program.
     * @param places One for each of the model's nodes(): where the model's origin is for that object.
     * @param glass Draws only what is glass, instead of all the rest.
     */
    void draw(const std::vector<ModelInstance>& places, bool glass = false) const;

private:
    const Model& m_model;
    GLuint       m_vao = 0;
    GLuint       m_placeBuffer = 0;
};

/**
 * @brief Draws many copies of a model whose objects all move, such as animals. The model must outlive it.
 */
class ModelHerd {
public:
    explicit ModelHerd(const Model& model);
    ~ModelHerd();
    ModelHerd(const ModelHerd&) = delete;
    ModelHerd& operator=(const ModelHerd&) = delete;

    /**
     * @brief Replaces every copy.
     * @param places Where the model's origin is for an object: first the first of the model's nodes() of every copy, then the second.
     */
    void setPlaces(const std::vector<ModelInstance>& places);

    /// Draws some of the copies with the current program.
    void draw(int level, int first, int count) const;

private:
    const Model& m_model;
    GLuint       m_vao = 0;
    GLuint       m_placeBuffer = 0;
    int          m_copies = 0;
};

/**
 * @brief Draws every copy of one model with a single instanced call. The model must outlive it.
 */
class ModelBatch {
public:
    explicit ModelBatch(const Model& model);
    ~ModelBatch();
    ModelBatch(const ModelBatch&) = delete;
    ModelBatch& operator=(const ModelBatch&) = delete;

    /// Replaces every copy. Meant for props that rarely change.
    void setInstances(const std::vector<ModelInstance>& instances);

    /// Draws with the current program.
    void draw() const;

    /// Draws the collision shapes with the current program, for debugging.
    void drawColliders() const;

private:
    GLuint  m_vao = 0;
    GLuint  m_instanceBuffer = 0;
    GLsizei m_indexCount = 0;
    GLsizei m_colliderIndexCount = 0;
    GLsizei m_firstColliderIndex = 0;
    GLsizei m_instanceCount = 0;
};

/**
 * @brief Draws copies of one model, all of it or a simpler version, with places from a buffer that many
 *        models share. The model must outlive it.
 */
class ModelLevels {
public:
    explicit ModelLevels(const Model& model);
    ~ModelLevels();
    ModelLevels(const ModelLevels&) = delete;
    ModelLevels& operator=(const ModelLevels&) = delete;

    /**
     * @brief Draws with the current program.
     * @param instances Buffer of ModelInstance.
     * @param first The first of them to draw, and `count` how many.
     */
    void draw(int level, GLuint instances, std::size_t first, GLsizei count) const;

    const Model& model() const { return m_model; }

private:
    const Model& m_model;
    GLuint       m_vao = 0;
};
