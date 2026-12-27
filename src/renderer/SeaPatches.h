/**
 * @file SeaPatches.h
 * @brief Draws the sea as square patches that get coarser with distance.
 */

#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <vector>

/**
 * @brief One small flat grid, drawn once per patch of sea that is in view.
 *
 * Works like TerrainPatches, but follows the camera without end and goes down to half a metre
 * per quad, so that waves can be seen in its shape. ocean.vert moves the vertices.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class SeaPatches
{
public:
    SeaPatches();
    ~SeaPatches();

    SeaPatches(const SeaPatches&) = delete;
    SeaPatches& operator=(const SeaPatches&) = delete;

    /**
     * @brief Chooses the patches in view.
     * @param viewProj Camera view-projection matrix.
     * @param cameraPos Camera position, which detail is based on. Must match `u_cameraPos`.
     * @param seaLevel Height of the sea without waves.
     */
    void select(const glm::mat4& viewProj, const glm::vec3& cameraPos, float seaLevel);

    /** @brief Draws them with the current shader program, nearest first. */
    void draw() const;

private:
    /** @brief Per-instance data, matching the attributes in ocean.vert. */
    struct Instance
    {
        glm::vec2 origin;   ///< Corner of the patch, in world X and Z.
        float     quadSize; ///< Metres per quad.
    };

    struct Selection;

    /** @brief Adds a patch, or the four finer patches inside it if it is too close. */
    void addPatch(const Selection& selection, int level, const glm::vec2& origin);

    GLuint  m_vao            = 0;
    GLuint  m_vertexBuffer   = 0; ///< Patch vertices, as whole quads from the patch origin.
    GLuint  m_indexBuffer    = 0;
    GLuint  m_instanceBuffer = 0; ///< Selected patches, rewritten by `select()`.
    GLsizei m_indexCount     = 0;
    std::vector<Instance> m_instances;
};
