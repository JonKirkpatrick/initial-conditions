/**
 * @file Locations.h
 * @brief The places a new game can start in: those that come with the game, and those that the player has made with Landfall.
 */

#pragma once

#include "environment/RegionFile.h"
#include "environment/TerrainManifest.h"

#include <array>
#include <atomic>
#include <cstdint>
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
    std::string level; ///< The file that Scene_IC_Camp loads: a level, or a region file.
    std::string land;  ///< Its region file.
    int         rows = 0, cols = 0;
    std::array<double, 4> outline{}; ///< As in Region.
    std::string   id;        ///< Of a region file. Empty for those of the game.
    std::uint64_t bytes = 0; ///< Size of the region file.

    bool isRegion() const { return !id.empty(); } ///< And so the player's own.
};

/**
 * @brief The list of locations. Those of the game are in a file that comes with it, those of the player in a folder that Git ignores.
 *
 * Every region file in that folder is a location, wherever it came from. Besides them it holds:
 *
 *     building/          the region that Landfall is making, and what it was asked for
 *     cache/             what it downloaded. Can be deleted at any time
 */
class Locations
{
public:
    explicit Locations(std::filesystem::path shipped = "locations.json", std::filesystem::path folder = "locations");

    /** @brief Looks again at what there is. Leaves out what has lost its files or can't be read. */
    void load();

    /** @brief Those of the game first, then the player's by their titles. */
    const std::vector<Location>& all() const { return m_all; }

    bool isTaken(const std::string& name) const; ///< Upper and lower case count as the same, as they do for files on a Mac.

    /**
     * @brief Deletes the file of a region, for good.
     * @throws std::runtime_error if it can't be deleted, or comes with the game.
     */
    void remove(const Location& location);

    const std::filesystem::path& folder() const { return m_folder; }
    std::filesystem::path building() const { return m_folder / "building"; }
    static std::string fileName(const Region& region) { return region.name + std::string(RegionFile::EXTENSION); }

    /** @brief Letters and digits only, beginning with a letter: "St. John's" becomes StJohns. Empty if nothing is left. */
    static std::string nameFor(const std::string& title);

private:
    std::filesystem::path    m_shipped, m_folder;
    std::vector<Location>    m_all;
    std::vector<std::string> m_files; ///< Names of all region files in lower case, also of those that can't be read.
};

/// Where a new game begins in a location.
struct StartPlace
{
    glm::vec2                place{ 0.0f };  ///< Metres.
    std::optional<glm::vec2> water;          ///< The nearest shore, if there is one nearby.
};

/**
 * @brief Finds a gentle, dry place off the roads, by the water if there is any, as near to the middle as possible.
 * @param isStopped Gives up once it is true.
 * @return Nothing if there is no such land.
 */
std::optional<StartPlace> findStart(const TerrainManifest& land, const std::atomic<bool>& isStopped = false);

/**
 * @brief The level of a new location.
 * @param pattern The contents of new_location.txt. What stands in braces there is filled in.
 * @param name Of the region. The plants depend on it.
 */
std::string levelFor(const std::string& pattern, const std::string& name, const StartPlace& start);

/** @brief new_location.txt. @throws std::runtime_error if it is missing. */
std::string levelPattern();

/** @brief The level of a region, or one made up on the spot if it came straight from Landfall and has none. */
std::string levelIn(const TerrainManifest& region);
