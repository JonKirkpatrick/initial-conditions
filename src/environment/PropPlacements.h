/**
 * @file PropPlacements.h
 * @brief Reads the file that says where each prop stands in the world.
 */

#pragma once
#include <SFML/System/Vector2.hpp>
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
};

/// Placements grouped by the model name given in assets.txt.
using PropPlacements = std::map<std::string, std::vector<PropPlacement>>;

/**
 * @brief Loads prop placements from a JSON file.
 *
 * Entries that cannot be used are reported and skipped; the rest still load.
 */
PropPlacements loadPropPlacements(const std::string& path);
