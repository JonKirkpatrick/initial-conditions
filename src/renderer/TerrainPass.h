/**
 * @file TerrainPass.h
 * @brief Draws the land into the G-buffer.
 */

#pragma once

#include "ecs/ComponentTypes.hpp"
#include "environment/Cover.h"
#include "renderer/TerrainPatches.h"

#include <GL/glew.h>
#include <SFML/Graphics/Color.hpp>
#include <SFML/System/Vector2.hpp>
#include <memory>

class TerrainStreamer;

/** @brief The grid of hexagons that can be drawn over the land. */
struct HexGrid
{
    bool         isCursor = false;   ///< Whether the mouse points at one of them.
    bool         isDrawn  = false;
    float        size     = 1.0f;
    sf::Vector2i hovered{ -1, -1 };  ///< The one under the mouse.
    sf::Color    colour;
};

/**
 * @brief Draws the land, once for its depth and once for how it looks.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class TerrainPass
{
public:
    TerrainPass();

    TerrainPass(const TerrainPass&) = delete;
    TerrainPass& operator=(const TerrainPass&) = delete;

    /** @brief Draws the land in view into the framebuffer that is bound. */
    void render(const CTransform3D& camTransform, const CCamera& camData, TerrainStreamer& terrain,
                float seaLevel, const CoverKinds& cover, const HexGrid& grid);

    /** @brief The mesh of the land, for its shadows. */
    TerrainPatches& patches() { return *m_terrainPatches; }

private:
    GLuint              m_terrainProgram;         ///< Shader program for terrain surface.
    GLuint              m_terrainDepthProgram;    ///< Shader program for terrain depth pre-pass.
    std::unique_ptr<TerrainPatches> m_terrainPatches;                       ///< Terrain mesh, drawn as patches.
};
