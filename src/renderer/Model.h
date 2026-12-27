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
#include "renderer/MaterialUBO.h"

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
     * Reads every mesh in the default scene with its node transforms applied. Textures,
     * skins and animations are ignored for now.
     * @return `false`, after printing the reason, if the file cannot be used.
     */
    bool loadFromFile(const std::string& path, const MaterialResolver& resolveMaterial);

    GLuint  vertexBuffer() const { return m_vbo; }
    GLuint  indexBuffer()  const { return m_ebo; }
    GLsizei indexCount()   const { return m_indexCount; }

private:
    GLuint  m_vbo = 0;
    GLuint  m_ebo = 0;
    GLsizei m_indexCount = 0;
};

/**
 * @brief Placement of one copy of a model. Must match common/meshInstance.glsl.
 */
struct ModelInstance {
    glm::vec4 positionAndScale; ///< XYZ world position of the model's origin + W uniform scale.
    glm::vec4 rotation;         ///< Unit quaternion as XYZW.

    static ModelInstance make(const glm::vec3& position, const glm::quat& rotation, float scale)
    {
        return { glm::vec4(position, scale), glm::vec4(rotation.x, rotation.y, rotation.z, rotation.w) };
    }
};
static_assert(sizeof(ModelInstance) == 32, "ModelInstance must be tightly packed");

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

private:
    GLuint  m_vao = 0;
    GLuint  m_instanceBuffer = 0;
    GLsizei m_indexCount = 0;
    GLsizei m_instanceCount = 0;
};
