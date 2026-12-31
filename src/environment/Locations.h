/**
 * @file Locations.h
 * @brief The places a new game can start in: those that come with the game, and those that the player has made with Landfall.
 */

#pragma once

#include <array>
#include <filesystem>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

/// A piece of the globe to make land from, as Landfall counts it: tiles of 1024 m from the north-west corner.
struct Region
{
    static constexpr int    SMALLEST = 3, LARGEST = 60; ///< Tiles along a side. Landfall takes no more than 60.
    static constexpr double TILE     = 1024.0;          ///< Metres.

    std::string title; ///< What the player calls it.
    std::string name;  ///< For files: letters and digits. See Locations::nameFor().
    double      north = 0.0, west = 0.0; ///< Degrees.
    int         rows = 0, cols = 0;

    /// Metres in a degree to the north and to the east. The same as wgs84() in Landfall's recipe.py.
    static glm::dvec2 metresPerDegree(double latitude);

    /// The latitude at which its degrees are measured.
    double scaleLatitude() const;

    /// North, west, south and east, in degrees.
    std::array<double, 4> outline() const;

    /// Why it can't be made, or nothing.
    std::string problem() const;

    /// The region file that Landfall reads.
    std::string recipe() const;
};

/// A place that a game can start in.
struct Location
{
    std::string name;  ///< As in Region.
    std::string title;
    std::string level; ///< The file that Scene_IC_Camp loads.
    int         rows = 0, cols = 0;
    std::array<double, 4> outline{}; ///< As in Region.
};

/**
 * @brief The list of locations. Those of the game are in a file that comes with it, those of the player in a folder that Git ignores.
 *
 * That folder holds:
 *
 *     manifest.json      the list
 *     <name>.txt         a level for each, free to be changed by hand
 *     regions/           what Landfall was asked for
 *     tiles/<name>/      what it made
 *     cache/             what it downloaded. Can be deleted at any time
 */
class Locations
{
public:
    explicit Locations(std::filesystem::path shipped = "locations.json", std::filesystem::path folder = "locations");

    /** @brief Reads both lists again. Leaves out whatever has lost its files. */
    void load();

    /** @brief Those of the game first, then the player's, the newest last. */
    const std::vector<Location>& all() const { return m_all; }

    bool isTaken(const std::string& name) const; ///< Upper and lower case count as the same, as they do for files on a Mac.

    /**
     * @brief Writes a level for a region that Landfall has made, and adds it to the list.
     * @param region What was made.
     * @param level The level's contents. See levelFor().
     * @throws std::runtime_error if it can't be written. Then the list stays as it was.
     */
    void add(const Region& region, const std::string& level);

    const std::filesystem::path& folder() const { return m_folder; }
    std::filesystem::path recipePath(const Region& region) const;
    std::filesystem::path terrainPath(const Region& region) const; ///< The manifest of its tiles.

    /** @brief Letters and digits only, beginning with a letter: "St. John's" becomes StJohns. Empty if nothing is left. */
    static std::string nameFor(const std::string& title);

private:
    std::filesystem::path m_shipped, m_folder;
    std::vector<Location> m_all;
};

/// Where a new game begins in a location.
struct StartPlace
{
    glm::vec2                place{ 0.0f };  ///< Metres.
    std::optional<glm::vec2> water;          ///< The nearest shore, if there is one nearby.
};

/**
 * @brief Finds a gentle, dry place off the roads, by the water if there is any, as near to the middle as possible.
 * @param terrain The manifest of the tiles.
 * @return Nothing if there is no such land.
 * @throws std::exception if the manifest can't be read.
 */
std::optional<StartPlace> findStart(const std::filesystem::path& terrain);

/**
 * @brief The level of a new location.
 * @param pattern The contents of new_location.txt. What stands in braces there is filled in.
 */
std::string levelFor(const std::string& pattern, const std::filesystem::path& terrain, const Region& region, const StartPlace& start);
