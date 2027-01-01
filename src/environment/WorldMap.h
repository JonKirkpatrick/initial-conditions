/**
 * @file WorldMap.h
 * @brief The outlines and towns of the whole world, and how a piece of them lies on a screen.
 */

#pragma once

#include <cstdint>
#include <filesystem>
#include <glm/glm.hpp>
#include <string>
#include <vector>

/// What part of the world a screen shows. Places are latitude and longitude, in degrees.
struct MapView
{
    glm::dvec2 middle{ 25.0, 0.0 };  ///< Latitude, longitude.
    double     scale = 3.0;          ///< Pixels per degree of latitude.
    glm::dvec2 size{ 1920.0, 1080.0 }; ///< Of the screen, in pixels.
    double     unit = 1.0;           ///< Pixels of this screen for one of a screen 1080 high.

    bool operator==(const MapView&) const = default;

    /// The whole world is drawn flat. Closer up, degrees of longitude get as narrow as they are, so that squares look square.
    double narrow() const;
    glm::dvec2 toScreen(glm::dvec2 place) const;
    glm::dvec2 toMap(glm::dvec2 pixel) const;

    void keepInside();
    void zoom(double factor, glm::dvec2 pixel); ///< What lies under the pixel stays there.
    void show(glm::dvec2 place, double degreesHigh);
};

/// Read from bin/world.json, which is made from Natural Earth and is the same as in Landfall.
class WorldMap
{
public:
    struct Town
    {
        std::string name, country;
        glm::dvec2  place;  ///< Latitude, longitude.
        double      rank;   ///< 0 for the most important ones.
    };

    /** @return `false` if there is no such map. */
    bool load(const std::filesystem::path& path);

    /**
     * @brief How much of each pixel is land, from 0 to 255, row by row from the top.
     */
    std::vector<std::uint8_t> paint(const MapView& view) const;

    const std::vector<Town>& towns() const { return m_towns; } ///< The most important ones first.
    const Town* nearestTown(glm::dvec2 place, double kilometres) const;

    /** @brief Towns whose name begins with these letters, and then those that have them anywhere. */
    std::vector<const Town*> find(const std::string& letters, std::size_t most) const;

private:
    struct Shape
    {
        std::vector<std::vector<glm::vec2>> rings; ///< Longitude, latitude. The first is its outline, the others are holes.
        glm::vec2 low, high;
    };
    /// Adds the share of each pixel that lies in the shapes to `into`, or takes it away.
    static void fill(const std::vector<Shape>& shapes, const MapView& view, float sign, std::vector<float>& into);

    std::vector<Shape> m_land, m_lakes;
    std::vector<Town>  m_towns;
};
