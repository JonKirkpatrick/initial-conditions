/**
 * @file TerrainPatches.h
 * @brief Draws the visible terrain grid as square patches that get coarser with distance.
 */

#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <vector>

class TerrainStreamer;

/**
 * @brief One small grid mesh, drawn once per terrain patch that is in view.
 * 
 * Every patch has the same number of quads. Each detail level doubles the quad size, and
 * therefore the patch size. The vertex shader blends a patch into the next coarser level
 * before that level takes over, so that changes in detail do not show.
 * 
 * Must be created and destroyed while the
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
     * 
     * Shadows must pass the main camera's position too, so that they are cast by the
     * same shape that is seen.
     * 
     * @param streamer Supplies the grid position and the height range of each patch.
     * @param viewProj Camera or light view-projection matrix.
     * @param cameraPos Main camera position, which detail is based on. Must match `u_cameraPos`.
     * @param finestLevel Most detailed level to use. 0 is full detail, 1 is half resolution.
     */
    void select(const TerrainStreamer& streamer, const glm::mat4& viewProj,
                const glm::vec3& cameraPos, int finestLevel);

    /** @brief Draws the selected patches with the current shader program. */
    void draw() const;

private:
    /** @brief Per-instance data, matching the attributes in common/terrainPatch.glsl. */
    struct Instance
    {
        glm::vec2 originTexel; ///< First texel of the patch in the visible grid.
        float     stride;      ///< Texels per quad.
        glm::vec2 morphRange;  ///< Distances where blending to the next level starts and ends.
    };

    struct Selection;

    /** @brief Adds a patch, or the four finer patches inside it if it is too close. */
    void addPatch(const Selection& selection, int level, int row, int col);

    GLuint  m_vao = 0;           ///< Vertex layout for the patch and its instances.
    GLuint  m_vertexBuffer = 0;  ///< Patch vertices, as whole quads from the patch origin.
    GLuint  m_indexBuffer = 0;   ///< Patch triangle indices.
    GLuint  m_instanceBuffer = 0;///< Selected patches, rewritten by `select()`.
    GLsizei m_indexCount = 0;    ///< Number of indices in one patch.
    std::vector<Instance> m_instances; ///< Selected patches.
};
