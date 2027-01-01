/**
 * @file TerrainManifest.h
 * @brief What there is to know about some land, and its tiles, in a region file.
 */

#pragma once

#include "core/WorldCoordinates.hpp"
#include "environment/RegionFile.h"

#include <SFML/System.hpp>
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

/// One kind of tile.
struct TerrainChannel
{
    const char* name;  ///< As the region lists it.
    const char* part;  ///< The kind of its parts in the region file.
    std::size_t bytes; ///< Of each tile.

    static const TerrainChannel HEIGHT, ROADS, WATER, COVER;
};

/**
 * @brief Describes some land: its place in the world, the bounds of its tiles, and which channels they have.
 *
 * Loaded once via loadFromFile() and treated as immutable afterwards: the worker thread of TerrainStreamer reads from it
 * concurrently with the main thread, so no field should be changed.
 */
struct TerrainManifest
{
    std::string                         name;
    sf::Vector2<double>                 worldOriginLatLon;    ///< Of the world-space origin (x = lat, y = lon).
    WorldCoordinates::Square::TileCoord tileBoundsUpperLeft;  ///< The smallest row and column.
    WorldCoordinates::Square::TileCoord tileBoundsLowerRight; ///< The largest ones.
    std::vector<std::string>            channels;             ///< Names of those there are, such as "roads".
    std::shared_ptr<const RegionFile>   region;               ///< The file, kept open.

    /**
     * @param path A region file.
     * @throws std::runtime_error if it can't be opened, or something is missing or makes no sense.
     */
    static TerrainManifest loadFromFile(const std::filesystem::path& path);

    bool hasChannel(const std::string& channelName) const;

    /** @brief One tile, or nothing if there is none, or none that can be read. Any thread can call this. */
    std::vector<std::uint8_t> readTile(const TerrainChannel& channel, WorldCoordinates::Square::TileCoord tile) const;
    /** @brief The same for height and water. */
    std::vector<float> readHeights(const TerrainChannel& channel, WorldCoordinates::Square::TileCoord tile) const;

    /** @brief The JSON that lists the ribbons of its roads, for readRibbons(). Empty if there are none that can be read. */
    std::string ribbons() const;
};
