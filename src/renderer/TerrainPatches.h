/**
 * @file TerrainPatches.h
 * @brief Draws the visible terrain grid as instanced square patches.
 */

#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <vector>

class TerrainStreamer;

/**
 * @brief One small grid mesh, drawn once per terrain patch that is in view.
 * 
 * Vertices sit exactly on height map texels. Must be created and destroyed while the
 * window's OpenGL context is active.
 */
class TerrainPatches
{
public:
    static constexpr int kQuadsPerSide = 64; ///< Quads along one side of a patch.

    TerrainPatches();
    ~TerrainPatches();

    TerrainPatches(const TerrainPatches&) = delete;
    TerrainPatches& operator=(const TerrainPatches&) = delete;

    /**
     * @brief Chooses the patches to draw, skipping those outside a view volume.
     * @param streamer Supplies the grid position and the height range of each patch.
     * @param viewProj Camera or light view-projection matrix.
     * @param stride Height map texels per quad. 1 is full detail, 2 is half resolution.
     */
    void select(const TerrainStreamer& streamer, const glm::mat4& viewProj, int stride);

    /** @brief Draws the selected patches with the current shader program. */
    void draw() const;

private:
    /** @brief Per-instance data, matching `a_patch` in common/terrainPatch.glsl. */
    struct Instance
    {
        glm::vec2 originTexel; ///< First texel of the patch in the visible grid.
        float     stride;      ///< Texels per quad.
    };

    GLuint  m_vao = 0;           ///< Vertex layout for the patch and its instances.
    GLuint  m_vertexBuffer = 0;  ///< Patch vertices, as whole quads from the patch origin.
    GLuint  m_indexBuffer = 0;   ///< Patch triangle indices.
    GLuint  m_instanceBuffer = 0;///< Selected patches, rewritten by `select()`.
    GLsizei m_indexCount = 0;    ///< Number of indices in one patch.
    std::vector<Instance> m_instances; ///< Selected patches.
};
