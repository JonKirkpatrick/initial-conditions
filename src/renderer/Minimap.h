/**
 * @file Minimap.h
 * @brief The small map of the HUD: a flat map in a lit frame, like the screen in a car.
 */

#pragma once

#include "ui/MapLook.h"

#include <GL/glew.h>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <glm/glm.hpp>
#include <vector>

class Renderer2D;
class TerrainStreamer;
struct RibbonLine;

/**
 * @brief Draws the map and its frame into a texture of its own, for the HUD to put on the screen.
 *
 * What lies ahead is up. The land comes from the tiles, and the roads from their ribbons, so bridges are on it too.
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Minimap
{
public:
    /// What it shows at the moment.
    struct View
    {
        glm::vec2 place;      ///< World X and Z of whoever is on the map.
        glm::vec2 ahead;      ///< Unit vector: where they look.
        glm::vec2 home;       ///< World X and Z of the mark for home.
        float     seaLevel;
        float     lamp;       ///< How bright its frame is, from 0 to 1.
        bool      isDark;     ///< Whether it is dark enough for the colours of the night.
        bool      isLarge;
    };

    explicit Minimap(MapLook look);
    ~Minimap();

    Minimap(const Minimap&) = delete;
    Minimap& operator=(const Minimap&) = delete;

    /** @brief The roads that it shows. */
    void setRoads(const std::vector<RibbonLine>& roads);

    /**
     * @brief Draws it again.
     * @param dt Seconds since the last time, over which light and colours change little by little.
     * @param screenSize Pixels of the screen that it is for.
     */
    void render(const View& view, float dt, sf::Vector2u screenSize, TerrainStreamer& terrain, Renderer2D& renderer, GLuint fullscreenVAO);

    GLuint            texture() const { return m_screen.texture; }
    sf::Vector2u      size()    const { return m_screen.size; }   ///< Pixels, with the frame and its glow.
    float             margin()  const { return m_margin; }        ///< Pixels from its edge to the edge of the map itself.
    const MapColours& colours() const { return m_colours; }

private:
    /// Something to draw into.
    struct Target
    {
        GLuint       framebuffer = 0, texture = 0;
        sf::Vector2u size{ 0, 0 };
    };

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

    static void resize(Target& target, sf::Vector2u size);
    static void remove(Target& target);
    void resizeAll(sf::Vector2u map);

    void drawLand(const View& view, TerrainStreamer& terrain, GLuint fullscreenVAO) const;
    void drawRoads(const View& view) const;
    void drawMarks(const View& view, Renderer2D& renderer) const;
    void drawFrame(GLuint fullscreenVAO) const;

    MapLook    m_look;
    MapColours m_colours;       ///< Those of now.
    float      m_night = 0.0f;  ///< From day to night, 0 to 1.
    float      m_glow  = 0.0f;  ///< Of the frame.
    bool       m_isNew = true;  ///< Nothing has been drawn yet, so nothing needs to change slowly.

    float     m_pixel  = 1.0f;  ///< Pixels for one on a screen 1080 high.
    float     m_scale  = 1.0f;  ///< Metres per pixel.
    float     m_margin = 0.0f;
    glm::vec2 m_anchor{ 0.0f }; ///< Where the player is, in pixels from the top left.

    GLuint m_landProgram, m_roadProgram, m_screenProgram;
    GLuint m_smoothFramebuffer = 0, m_smoothBuffer = 0; ///< With several samples for each pixel.
    Target m_map, m_screen;

    GLuint                                 m_roadVAO = 0, m_roadVBO = 0;
    std::array<std::vector<Piece>, KINDS>  m_roads;
};
