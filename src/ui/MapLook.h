/**
 * @file MapLook.h
 * @brief How the small map looks: its sizes, and its colours by day and by night.
 */

#pragma once

#include "environment/Cover.h"

#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <string>

/// The colours of the map. Each has a value from 0 to 1 for red, green, blue and opacity.
struct MapColours
{
    enum Part : std::size_t { Water, Border, Path, Street, Main, Highway, Text, Label, Player, Home, PARTS };

    std::array<glm::vec4, static_cast<std::size_t>(Cover::Count)> cover{}; ///< In the order of Cover.
    std::array<glm::vec4, PARTS>                                  parts{};

    /// Those between two others: `share` is 0 for the first and 1 for the second.
    static MapColours between(const MapColours& a, const MapColours& b, float share);
};

struct MapLook
{
    float      metresPerPixel = 5.0f;       ///< Pixels here are those of a screen 1080 high.
    glm::vec2  small{ 300.0f, 210.0f };
    glm::vec2  large{ 760.0f, 540.0f };
    MapColours day, night;
};

/**
 * @brief Loads it from a JSON file.
 *
 * What cannot be used is reported and left as it is: colours that are missing are grey.
 */
MapLook loadMapLook(const std::string& path);
