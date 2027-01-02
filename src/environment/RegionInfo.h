/**
 * @file RegionInfo.h
 * @brief What a region file says about itself, its picture and its level. Landfall writes the first two.
 */

#pragma once

#include "environment/RegionFile.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

/** @brief Text from a file for the screen: one line, and of at most so many bytes. */
std::string tidyText(std::string text, std::size_t longest = 120);

/// What a region is, without its land.
struct RegionInfo
{
    std::string           id;     ///< No two regions have the same, even if they have the same name.
    std::string           name;   ///< As in Region: letters and digits.
    std::string           title;  ///< What the player calls it.
    std::string           author; ///< Who made it, if they care to say.
    std::string           made;   ///< The day, such as 2027-01-31.
    int                   rows = 0, cols = 0;
    std::array<double, 4> outline{}; ///< North, west, south and east, in degrees.
    std::vector<std::string> credits; ///< Whose data it is made of. They have to stay with it.

    /** @throws std::runtime_error if it makes no sense. */
    static RegionInfo of(const RegionFile& region);
};

/// A small picture of the land from above, north up.
struct RegionPicture
{
    int width = 0, height = 0;
    std::vector<std::uint8_t> pixels; ///< Red, green and blue of each.

    /** @brief That of a region. Empty if it has none that can be read. */
    static RegionPicture of(const RegionFile& region);
};

/**
 * @brief The lines of a level that a region may have, since it may come from anyone.
 *
 * It may say where one starts, and which animals, vehicles and weather there are. Files it may name only if they lie right in
 * the game's folder. What lets an agent work on critters is left out, and so is its terrain, which is the region's own.
 */
std::string safeLevel(const std::string& level);

/** @brief The level of a region, or nothing if it has none yet. @throws std::runtime_error if it is damaged. */
std::optional<std::string> levelOf(const RegionFile& region);
