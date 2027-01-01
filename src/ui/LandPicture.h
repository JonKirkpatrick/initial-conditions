/**
 * @file LandPicture.h
 * @brief A whole region from above, as a picture for a map. Needs no window.
 */

#pragma once

#include "ui/MapLook.h"

#include <atomic>
#include <cstdint>
#include <vector>

struct TerrainManifest;

struct LandPicture
{
    /// Metres that it begins west and north of the region's corner: the first height is that of the corner itself, so its texel reaches over it.
    static constexpr float OVER = 2.0f;

    int   width = 0, height = 0;
    float metresPerPixel = 0.0f;
    std::vector<std::uint8_t> pixels; ///< Red, green, blue and opacity, from the north-west.
};

/**
 * @brief Paints water, what covers the land, and the light on its hills.
 *
 * Reads every tile, which takes a while for a large region. Any thread can call this.
 *
 * @param side Pixels along its longer side, at most.
 * @param done Counts up to 1 while it goes on.
 * @param isStopped Gives up once it is true. The picture is empty then.
 */
LandPicture paintLand(const TerrainManifest& land, const MapColours& colours, int side, std::atomic<float>& done, const std::atomic<bool>& isStopped);
