#include "environment/Topography.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"

namespace Topography {

    float heightAt(const TerrainContext& ctx, sf::Vector2f worldPos) {
        using namespace WorldCoordinates::Square;

        if (!ctx.streamer) {
            return kNoDataHeight;
        }

        TileCoord originTile = ctx.streamer->getOriginTile();
        TileCoord absoluteTile = worldPosToAbsoluteTile(worldPos, originTile);
        const float* tileBuffer = ctx.streamer->getTileData(absoluteTile);

        if (!tileBuffer) {
            return kNoDataHeight;
        }

        constexpr float kTileSizeM = kTexelSizeM * kTileResolution;
        int localColIdx = absoluteTile.col - originTile.col;
        int localRowIdx = absoluteTile.row - originTile.row;

        float tileMinX = localColIdx * kTileSizeM;
        float tileMinZ = localRowIdx * kTileSizeM;

        float localX = (worldPos.x - tileMinX) / kTexelSizeM;
        float localZ = (worldPos.y - tileMinZ) / kTexelSizeM;

        // The last texel reaches to the first one of the next tile, which the apron repeats
        localX = std::clamp(localX, 0.0f, static_cast<float>(kTileResolution));
        localZ = std::clamp(localZ, 0.0f, static_cast<float>(kTileResolution));

        int tx0 = std::min(static_cast<int>(localX), kTileResolution - 1);
        int tz0 = std::min(static_cast<int>(localZ), kTileResolution - 1);

        float fx = localX - static_cast<float>(tx0);
        float fz = localZ - static_cast<float>(tz0);

        int bX0 = tx0;
        int bZ0 = tz0;

        constexpr int kStride = kTileResolution + kApronTexels; // 257
        
        bX0 = std::clamp(bX0, 0, kTileResolution - 1); 
        bZ0 = std::clamp(bZ0, 0, kTileResolution - 1);

        size_t idx00 = static_cast<size_t>(bZ0) * kStride + bX0;
        size_t idx10 = idx00 + 1;
        size_t idx01 = idx00 + kStride;
        size_t idx11 = idx01 + 1;

        float h00 = tileBuffer[idx00];
        float h10 = tileBuffer[idx10];
        float h01 = tileBuffer[idx01];
        float h11 = tileBuffer[idx11];

        return (h00 + fx * (h10 - h00)) * (1.0f - fz) + (h01 + fx * (h11 - h01)) * fz;
    }

    float toRoad(const TerrainContext& ctx, sf::Vector2f worldPos) {
        using namespace WorldCoordinates::Square;
        if (!ctx.streamer) return Roads::RANGE;

        const TileCoord     origin = ctx.streamer->getOriginTile();
        const TileCoord     tile   = worldPosToAbsoluteTile(worldPos, origin);
        const std::uint8_t* roads  = ctx.streamer->getRoadData(tile);
        if (!roads) return Roads::RANGE;

        constexpr float kTileSizeM = kTexelSizeM * kTileResolution;
        return Roads::toEdge(roads, worldPos.x - (tile.col - origin.col) * kTileSizeM, worldPos.y - (tile.row - origin.row) * kTileSizeM);
    }

    std::uint8_t coverAt(const TerrainContext& ctx, sf::Vector2f worldPos) {
        using namespace WorldCoordinates::Square;
        if (!ctx.streamer) return 0;

        const TileCoord     origin = ctx.streamer->getOriginTile();
        const TileCoord     tile   = worldPosToAbsoluteTile(worldPos, origin);
        const std::uint8_t* cover  = ctx.streamer->getCoverData(tile);
        if (!cover) return 0;

        const auto texel = [](float at, int first) { return std::clamp(static_cast<int>(std::lround(at / kTexelSizeM)) - first * kTileResolution, 0, kTileResolution); };
        return cover[texel(worldPos.y, tile.row - origin.row) * (kTileResolution + kApronTexels) + texel(worldPos.x, tile.col - origin.col)];
    }

    std::optional<Inland> inlandWaterAt(const TerrainContext& ctx, sf::Vector2f worldPos) {
        using namespace WorldCoordinates::Square;
        if (!ctx.streamer) return std::nullopt;

        const TileCoord origin = ctx.streamer->getOriginTile();
        const TileCoord tile   = worldPosToAbsoluteTile(worldPos, origin);
        const float*    water  = ctx.streamer->getWaterData(tile);
        if (!water) return std::nullopt;

        constexpr float kTileSizeM = kTexelSizeM * kTileResolution;
        constexpr int   kStride    = kTileResolution + kApronTexels;
        const float x   = std::clamp(worldPos.x / kTexelSizeM - (tile.col - origin.col) * (kTileSizeM / kTexelSizeM), 0.0f, static_cast<float>(kTileResolution));
        const float z   = std::clamp(worldPos.y / kTexelSizeM - (tile.row - origin.row) * (kTileSizeM / kTexelSizeM), 0.0f, static_cast<float>(kTileResolution));
        const int   col = std::min(static_cast<int>(x), kTileResolution - 1), row = std::min(static_cast<int>(z), kTileResolution - 1);
        const float right = x - col, down = z - row;

        // Only where all four corners have some, as InlandPatches draws it
        const float* corner = water + row * kStride + col;
        const float  nw = corner[0], ne = corner[1], sw = corner[kStride], se = corner[kStride + 1];
        if (std::min({ nw, ne, sw, se }) <= TerrainStreamer::kNoWater) return std::nullopt;
        return Inland{ (nw + right * (ne - nw)) * (1.0f - down) + (sw + right * (se - sw)) * down,
                       glm::vec2((1.0f - down) * (ne - nw) + down * (se - sw), (1.0f - right) * (sw - nw) + right * (se - ne)) / kTexelSizeM };
    }

    sf::Vector3f normalAt(const TerrainContext& ctx, sf::Vector2f worldPos) {
        using namespace WorldCoordinates::Square;

        if (!ctx.streamer) {
            return sf::Vector3f(0.0f, 1.0f, 0.0f);
        }

        TileCoord originTile = ctx.streamer->getOriginTile();
        TileCoord absoluteTile = worldPosToAbsoluteTile(worldPos, originTile);

        const float* tileBuffer = ctx.streamer->getTileData(absoluteTile);
        if (!tileBuffer) {
            return sf::Vector3f(0.0f, 1.0f, 0.0f); 
        }

        constexpr float kTileSizeM = kTexelSizeM * kTileResolution;
        int localColIdx = absoluteTile.col - originTile.col;
        int localRowIdx = absoluteTile.row - originTile.row;

        float tileMinX = localColIdx * kTileSizeM;
        float tileMinZ = localRowIdx * kTileSizeM;

        float localX = (worldPos.x - tileMinX) / kTexelSizeM;
        float localZ = (worldPos.y - tileMinZ) / kTexelSizeM;

        // The last texel reaches to the first one of the next tile, which the apron repeats
        localX = std::clamp(localX, 0.0f, static_cast<float>(kTileResolution));
        localZ = std::clamp(localZ, 0.0f, static_cast<float>(kTileResolution));

        int tx0 = std::min(static_cast<int>(localX), kTileResolution - 1);
        int tz0 = std::min(static_cast<int>(localZ), kTileResolution - 1);

        float fx = localX - static_cast<float>(tx0);
        float fz = localZ - static_cast<float>(tz0);

        int bX0 = tx0;
        int bZ0 = tz0;

        constexpr int kStride = kTileResolution + kApronTexels; // 257
        bX0 = std::clamp(bX0, 0, kTileResolution - 1); 
        bZ0 = std::clamp(bZ0, 0, kTileResolution - 1);

        size_t idx00 = static_cast<size_t>(bZ0) * kStride + bX0;
        size_t idx10 = idx00 + 1;
        size_t idx01 = idx00 + kStride;
        size_t idx11 = idx01 + 1;

        float h00 = tileBuffer[idx00];
        float h10 = tileBuffer[idx10];
        float h01 = tileBuffer[idx01];
        float h11 = tileBuffer[idx11];

        float dHdx = (1.0f - fz) * (h10 - h00) + fz * (h11 - h01);
        float dHdz = (1.0f - fx) * (h01 - h00) + fx * (h11 - h10);

        sf::Vector3f normal(-dHdx / kTexelSizeM, 1.0f, -dHdz / kTexelSizeM);

        float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
        if (length > 0.0f) {
            normal.x /= length; normal.y /= length; normal.z /= length;
        }
        return normal;
    }
}