/**
 * @file InlandPatches.h
 * @brief Draws the surface of lakes and rivers, one mesh for each terrain tile that has any.
 */

#pragma once

#include "core/WorldCoordinates.hpp"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <map>
#include <utility>
#include <vector>

class TerrainStreamer;

/**
 * @brief Keeps the meshes of the tiles in view. inland.vert draws them.
 *
 * The surface goes on a little below the banks, so the shore is wherever the land comes through it.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class InlandPatches
{
public:
    InlandPatches() = default;
    ~InlandPatches();

    InlandPatches(const InlandPatches&) = delete;
    InlandPatches& operator=(const InlandPatches&) = delete;

    /**
     * @brief Makes meshes for tiles that have come into view, lets go of others, and chooses those to draw.
     * @param viewProj Camera view-projection matrix.
     * @param seaLevel Water that is no higher belongs to the sea.
     */
    void select(const TerrainStreamer& terrain, const glm::mat4& viewProj, const glm::vec3& camera, float seaLevel);

    /** @brief Draws them with the current shader program, nearest first. */
    void draw() const;

    bool empty() const { return m_chosen.empty(); }

    /** @brief A corner of the mesh, matching the attributes in inland.vert. */
    struct Vertex
    {
        glm::vec3 place;
        glm::vec2 rise; ///< Metres it rises per metre along X and Z.
    };

    /** @brief The surface of one tile. */
    struct Mesh
    {
        std::vector<Vertex> vertices;
        std::vector<GLuint> indices;
    };

    /**
     * @param water, land Heights of a tile, laid out as TerrainStreamer has them.
     * @param corner World X and Z of its north-western corner.
     */
    static Mesh build(const float* water, const float* land, const glm::vec2& corner, float seaLevel);

private:
    struct Patch
    {
        GLuint    vao = 0, vertices = 0, indices = 0;
        GLsizei   count = 0;
        glm::vec3 low{ 0.0f }, high{ 0.0f };
    };
    static void release(Patch& patch);

    std::map<std::pair<int, int>, Patch> m_patches; ///< By row and column of the tile. Also those without any water.
    std::vector<const Patch*>            m_chosen;
};
