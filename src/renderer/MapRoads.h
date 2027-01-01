/**
 * @file MapRoads.h
 * @brief The roads of a map, as lines that stay sharp however near one comes. The small map and the one of landmarks share them.
 */

#pragma once

#include "ui/MapLook.h"

#include <GL/glew.h>
#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <vector>

struct RibbonLine;

/**
 * @brief Must be created and destroyed while the window's OpenGL context is active.
 */
class MapRoads
{
public:
    /// Which part of the world the bound framebuffer shows.
    struct Frame
    {
        glm::vec2 place;  ///< World X and Z of the anchor.
        glm::vec2 ahead;  ///< Unit vector: the way that is up. North is (0, -1).
        glm::vec2 anchor; ///< Pixels from the top left.
        glm::vec2 size;   ///< Pixels.
        float     scale;  ///< Metres per pixel.
        float     pixel;  ///< Pixels for one on a screen 1080 high.
    };

    MapRoads();
    ~MapRoads();

    MapRoads(const MapRoads&) = delete;
    MapRoads& operator=(const MapRoads&) = delete;

    void set(const std::vector<RibbonLine>& roads);
    void draw(const Frame& frame, const MapColours& colours) const;

private:
    /// The kinds of roads, those that lie on top last.
    enum Kind : std::size_t { Path, Street, Main, Highway, KINDS };

    /// One road among the vertices.
    struct Piece
    {
        GLint     first;
        GLsizei   count;
        glm::vec2 centre;
        float     reach; ///< Metres from there that all of it lies within.
    };

    GLuint m_program, m_vao = 0, m_vbo = 0;
    std::array<std::vector<Piece>, KINDS> m_roads;
};
