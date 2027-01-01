/**
 * @file RegionMap.h
 * @brief A whole region on a large map that one can move and zoom: its land, and its roads.
 */

#pragma once

#include "renderer/MapRoads.h"
#include "ui/LandPicture.h"

#include <GL/glew.h>
#include <SFML/Graphics/Texture.hpp>
#include <array>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

class Renderer2D;

/// What part of a region a screen shows. Places are X and Z in the world, in metres: east and south of its north-west corner.
struct RegionView
{
    glm::dvec2 middle{ 0.0 };
    double     scale = 1.0;            ///< Metres per pixel.
    glm::dvec2 size{ 1920.0, 1080.0 }; ///< Of the screen, in pixels.
    double     unit = 1.0;             ///< Pixels of this screen for one of a screen 1080 high.
    glm::dvec2 land{ 1024.0 };         ///< How large the region is, in metres.

    bool operator==(const RegionView&) const = default;

    glm::dvec2 toScreen(glm::dvec2 place) const { return (place - middle) / scale + size / 2.0; }
    glm::dvec2 toWorld(glm::dvec2 pixel) const { return middle + (pixel - size / 2.0) * scale; }

    double furthest() const; ///< The scale at which all of it fits.
    void showAll();
    void zoom(double factor, glm::dvec2 pixel); ///< What lies under the pixel stays there.
    void keepInside();
};

/**
 * @brief Draws it into a texture, which is only done again when something has changed.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class RegionMap
{
public:
    explicit RegionMap(MapColours colours);
    ~RegionMap();

    RegionMap(const RegionMap&) = delete;
    RegionMap& operator=(const RegionMap&) = delete;

    void setLand(const LandPicture& land);
    void setRoads(const std::vector<RibbonLine>& roads);

    void render(const RegionView& view, Renderer2D& renderer);
    GLuint texture() const { return m_texture; } ///< As large as the view. Its bottom row comes first.

private:
    void resize(glm::ivec2 size);

    MapColours  m_colours;
    MapRoads    m_roads;
    sf::Texture m_land;
    glm::vec2   m_from{ 0.0f };        ///< Where the picture of the land begins, in the world.
    float       m_metresPerPixel = 0.0f;
    std::optional<RegionView> m_drawn; ///< What the texture shows.

    glm::ivec2 m_size{ 0 };
    GLuint m_smoothFramebuffer = 0, m_smoothBuffer = 0; ///< With several samples for each pixel.
    GLuint m_framebuffer = 0, m_texture = 0;
};
