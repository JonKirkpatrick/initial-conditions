#include "ui/LandPicture.h"

#include "core/WorldCoordinates.hpp"
#include "environment/TerrainManifest.h"

#include <algorithm>
#include <cmath>
#include <thread>

LandPicture paintLand(const TerrainManifest& land, const MapColours& colours, int side, std::atomic<float>& done, const std::atomic<bool>& isStopped)
{
    using WorldCoordinates::Square::kTexelSizeM;
    constexpr int   TEXELS = WorldCoordinates::Square::kTileResolution, ROW = TEXELS + WorldCoordinates::Square::kApronTexels;
    constexpr float SEA = 0.0f, LIGHT = 0.9f, DARKEST = 0.72f, BRIGHTEST = 1.12f; // How much slopes change the colours

    const auto [firstRow, firstCol] = land.tileBoundsUpperLeft;
    const int rows = land.tileBoundsLowerRight.row - firstRow + 1, cols = land.tileBoundsLowerRight.col - firstCol + 1;
    int step = 1; // Texels for a pixel
    while (std::max(rows, cols) * TEXELS / step > side && step < TEXELS) step *= 2;
    const int across = TEXELS / step; // Pixels of a tile

    LandPicture picture{ cols * across, rows * across, kTexelSizeM * static_cast<float>(step), {} };
    picture.pixels.resize(std::size_t{ 4 } * picture.width * picture.height);

    std::atomic<int> tiles = 0;
    // Half of the cores, as in the rest of the game: this runs on a thread of its own, which doesn't know of that
    const int workers = std::max(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1);
    #pragma omp parallel for collapse(2) schedule(dynamic) num_threads(workers)
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col)
        {
            if (isStopped) continue;
            const WorldCoordinates::Square::TileCoord tile{ firstRow + row, firstCol + col };
            const auto heights = land.readHeights(TerrainChannel::HEIGHT, tile), water = land.readHeights(TerrainChannel::WATER, tile);
            const auto cover   = land.readTile(TerrainChannel::COVER, tile);
            const auto colourAt = [&](int x, int z) -> glm::vec3
            {
                const std::size_t at = static_cast<std::size_t>(z) * ROW + x;
                const glm::vec3 wet(colours.parts[MapColours::Water]);
                if (heights.empty() || heights[at] <= std::max(SEA, water.empty() ? SEA : water[at])) return wet;
                const std::size_t kind = cover.empty() || cover[at] >= colours.cover.size() ? 0 : cover[at];
                const float east = heights[at + 1] - heights[at], south = heights[at + ROW] - heights[at]; // It comes from the north-west
                return glm::vec3(colours.cover[kind]) * std::clamp(1.0f + LIGHT * 0.5f * (east + south) / kTexelSizeM, DARKEST, BRIGHTEST);
            };
            for (int v = 0; v < across; ++v)
                for (int u = 0; u < across; ++u)
                {
                    glm::vec3 sum(0.0f);
                    for (int z = v * step; z < (v + 1) * step; ++z)
                        for (int x = u * step; x < (u + 1) * step; ++x) sum += colourAt(x, z);
                    const glm::vec3 colour = glm::clamp(sum / static_cast<float>(step * step), 0.0f, 1.0f) * 255.0f + 0.5f;
                    std::uint8_t* pixel = &picture.pixels[4 * (static_cast<std::size_t>(row * across + v) * picture.width + col * across + u)];
                    pixel[0] = static_cast<std::uint8_t>(colour.r), pixel[1] = static_cast<std::uint8_t>(colour.g), pixel[2] = static_cast<std::uint8_t>(colour.b), pixel[3] = 255;
                }
            done = static_cast<float>(++tiles) / static_cast<float>(rows * cols);
        }
    if (isStopped) return {};
    return picture;
}
