/**
 * @file PropPlacements.h
 * @brief Reads the file that says where each prop stands in the world.
 */

#pragma once
#include <SFML/System/Vector2.hpp>
#include <array>
#include <map>
#include <string>
#include <vector>

/**
 * @brief Where one prop stands. Its height comes from the terrain.
 */
struct PropPlacement {
    sf::Vector2f position;     ///< World X and Z in metres.
    float        yaw   = 0.0f; ///< Degrees, counter-clockwise from above; 0 faces north (-Z).
    float        scale = 1.0f; ///< Uniform scale.
    float        stretch = 1.0f; ///< Extra scale along the model's X axis.

    /// How it meets the terrain.
    enum class Footing {
        Point,   ///< At the height below its origin.
        Slanted, ///< Follows the ground between its ends, with everything upright still upright.
        Level,   ///< At the highest ground between its ends.
        Hinged   ///< As level, but tilts up from its origin where the ground rises in the way of its far end.
    };
    Footing footing = Footing::Point;
    float swing = 0.0f;                 ///< Degrees a hinged prop is turned clockwise from its yaw.
    std::array<sf::Vector2f, 2> ends{}; ///< World X and Z, unless it stands on a point.
    float length = 1.0f;                ///< Of the model from one end to the other, in metres. Only if slanted.
};

/// Placements grouped by the model name given in assets.txt.
using PropPlacements = std::map<std::string, std::vector<PropPlacement>>;

/**
 * @brief Loads prop placements from a JSON file.
 *
 * Entries that cannot be used are reported and skipped; the rest still load.
 */
PropPlacements loadPropPlacements(const std::string& path);
