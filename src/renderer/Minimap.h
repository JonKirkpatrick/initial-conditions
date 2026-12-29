/**
 * @file Minimap.h
 * @brief The land around the player from above, for the HUD.
 */

#pragma once

#include <GL/glew.h>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

class Renderer2D;
class TerrainStreamer;

/**
 * @brief Draws the map into a texture of its own.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Minimap
{
public:
    Minimap();
    ~Minimap();

    Minimap(const Minimap&) = delete;
    Minimap& operator=(const Minimap&) = delete;

    /**
     * @brief Draws the map again, with a mark for home.
     * @param maxHeight Height of the land that gets the last colour.
     */
    void render(const sf::Vector3f& playerPos, sf::Vector2f homeLocationXZ, float seaLevel, float maxHeight,
                TerrainStreamer& terrain, Renderer2D& renderer, GLuint fullscreenVAO);

    GLuint       texture() const { return m_minimapTexture; }
    unsigned int size()    const { return m_minimapTextureSize; } ///< Pixels along each side.

private:
    /** @brief Creates the framebuffer and texture the minimap is rendered into. */
    void initMinimapTarget();

    GLuint              m_minimapProgram;                                      ///< Shader program for radar minimap.
    GLuint              m_minimapFBO                                = 0;    ///< Framebuffer for rendering the tactical minimap.
    GLuint              m_minimapTexture                            = 0;    ///< Colour texture backing the tactical minimap display.
    unsigned int        m_minimapTextureSize                        = 256;  ///< Resolution dimension for minimap texture.
};
