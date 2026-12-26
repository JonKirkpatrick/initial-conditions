/**
 * @file Renderer2D.h
 * @brief Shader-based 2D renderer for the menu and HUD.
 * 
 * SFML draws with fixed-function OpenGL, which does not exist in the core-profile
 * contexts that macOS provides for OpenGL 4.1. This class takes SFML sprites, shapes
 * and text as layout data only, and draws them with the engine's own shader.
 */

#pragma once

#include <GL/glew.h>
#include <SFML/Graphics.hpp>
#include <vector>

/**
 * @brief Batches textured triangles and draws them over the bound framebuffer.
 * 
 * Call `begin()`, any number of draw functions, then `end()`. Must be created and
 * destroyed while the window's OpenGL context is active.
 */
class Renderer2D
{
public:

    /**
     * @brief Creates the vertex buffer and the white texture used by untextured geometry.
     * @param program Linked `UI` shader program.
     */
    explicit Renderer2D(GLuint program);
    ~Renderer2D();

    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;

    /**
     * @brief Sets the viewport and blend state for drawing in pixel coordinates.
     * @param targetSize Size in pixels of the currently bound framebuffer.
     */
    void begin(sf::Vector2u targetSize);

    /** @brief Draws anything still batched and unbinds the renderer's OpenGL objects. */
    void end();

    /** @brief Draws a sprite using its texture, texture rect, colour and transform. */
    void draw(const sf::Sprite& sprite);

    /** @brief Draws a convex shape's fill and outline. The shape's texture is ignored. */
    void draw(const sf::Shape& shape);

    /** @brief Draws a single line of regular-style text. Outlines and styles are ignored. */
    void draw(const sf::Text& text);

    /**
     * @brief Fills a circle with a texture that was rendered by OpenGL (bottom row first).
     * @param circle Supplies the radius, point count, fill colour and transform.
     * @param texture OpenGL texture name.
     * @param textureSize Texture dimensions in pixels.
     */
    void drawRenderedTexture(const sf::CircleShape& circle, GLuint texture, sf::Vector2u textureSize);

private:

    struct Vertex
    {
        sf::Vector2f pos;    ///< Position in target pixels.
        sf::Vector2f texel;  ///< Texture coordinate in texture pixels.
        sf::Color    color;  ///< Tint, multiplied with the texture sample.
    };

    /** @brief Selects the texture for following geometry, drawing the batch if it changes. */
    void useTexture(GLuint texture);

    /** @brief Batches an axis-aligned rectangle after applying `transform`. */
    void addQuad(const sf::Transform& transform, const sf::FloatRect& rect,
                 const sf::FloatRect& texels, sf::Color color);

    /** @brief Uploads and draws the current batch. */
    void flush();

    GLuint m_program = 0;           ///< UI shader program, owned by Assets.
    GLuint m_vao = 0;               ///< Vertex layout for `Vertex`.
    GLuint m_vbo = 0;               ///< Streaming vertex buffer.
    GLuint m_whiteTexture = 0;      ///< 1x1 white texture for solid colours.
    GLuint m_currentTexture = 0;    ///< Texture used by the current batch.
    std::vector<Vertex> m_vertices; ///< Triangles waiting to be drawn.
};
