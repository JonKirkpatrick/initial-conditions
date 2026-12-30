#include "environment/Roads.h"
#include <algorithm>
#include <fstream>

namespace Roads {

Tile none()
{
    return Tile(bytesOf(), 255); // Far from any road
}

Tile load(const std::filesystem::path& path)
{
    Tile tile = none();
    constexpr std::size_t FULL = 2u * SIDE * SIDE;
    std::error_code error;
    if (std::filesystem::file_size(path, error) != FULL || error) return tile;
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(tile.data()), FULL)) return none();

    // Each level is the average of four texels of the one before
    const std::uint8_t* from = tile.data();
    std::uint8_t*       to   = tile.data() + FULL;
    for (int level = 1; level < LEVELS; ++level)
    {
        const int before = sideOf(level - 1), side = sideOf(level);
        for (int row = 0; row < side; ++row)
            for (int col = 0; col < side; ++col)
                for (int channel = 0; channel < 2; ++channel)
                {
                    const std::uint8_t* corner = from + 2 * (2 * row * before + 2 * col) + channel;
                    *to++ = static_cast<std::uint8_t>((corner[0] + corner[2] + corner[2 * before] + corner[2 * before + 2] + 2) / 4);
                }
        from += 2 * before * before;
    }
    return tile;
}

float toEdge(const std::uint8_t* tile, float metresEast, float metresSouth)
{
    const float x = std::clamp(metresEast / TEXEL, 0.0f, SIDE - 1.0f), z = std::clamp(metresSouth / TEXEL, 0.0f, SIDE - 1.0f);
    const int   col = std::min(static_cast<int>(x), SIDE - 2), row = std::min(static_cast<int>(z), SIDE - 2);
    const float right = x - col, down = z - row;
    const auto  at = [&](int r, int c) { return static_cast<float>(tile[2 * (r * SIDE + c)]); };
    const float value = (at(row, col) * (1 - right) + at(row, col + 1) * right) * (1 - down)
                      + (at(row + 1, col) * (1 - right) + at(row + 1, col + 1) * right) * down;
    return value / 255.0f * 2.0f * RANGE - RANGE;
}

} // namespace Roads
