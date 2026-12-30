/**
 * @file Roads.h
 * @brief The roads of a terrain tile: how far it is to the edge of the nearest one, and whether it is paved.
 */

#pragma once
#include <cstdint>
#include <filesystem>
#include <vector>

namespace Roads {

// Texels are finer than those of the heights, and hold two bytes: metres to the edge, and how paved the road is.
// SIDE, TEXEL and RANGE must match common/roads.glsl, and the tiles that Landfall makes
constexpr int   SIDE   = 513;   ///< Texels along a tile. The first and the last lie on its edges.
constexpr float TEXEL  = 2.0f;  ///< Metres.
constexpr float RANGE  = 8.0f;  ///< Metres to the edge that a texel can tell, inwards and outwards.
constexpr int   LEVELS = 5;     ///< Of the texture: the tile itself, and smaller ones for further away.

/// Texels along one side of a level.
constexpr int sideOf(int level) { return SIDE >> level; }

/// Bytes of a tile with all its levels, one after the other.
constexpr std::size_t bytesOf()
{
    std::size_t bytes = 0;
    for (int level = 0; level < LEVELS; ++level) bytes += 2u * sideOf(level) * sideOf(level);
    return bytes;
}

using Tile = std::vector<std::uint8_t>; ///< bytesOf() of them.

/// A tile without any road.
Tile none();

/// Reads a tile and makes its smaller levels. Without a file of the right size there are no roads.
Tile load(const std::filesystem::path& path);

/// Metres from a place to the edge of the nearest road: negative on it, RANGE at most.
float toEdge(const std::uint8_t* tile, float metresEast, float metresSouth);

} // namespace Roads
