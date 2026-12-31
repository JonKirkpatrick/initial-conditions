#include "environment/TerrainStreamer.h"
#include "core/WorldCoordinates.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <nlohmann/json.hpp>

using WorldCoordinates::Square::TileCoord;
using json = nlohmann::json;

namespace {
    constexpr int kHalfWindow = WorldCoordinates::Square::kStreamerGridDim / 2;
}

TerrainManifest TerrainManifest::loadFromFile(const std::filesystem::path& manifestPath)
{
    std::ifstream file(manifestPath);
    if (!file.is_open())
    {
        throw std::runtime_error("Failed to open terrain manifest file: " + manifestPath.string());
    }

    json data;
    try
    {
        file >> data;
    }
    catch (const json::parse_error& e)
    {
        throw std::runtime_error("JSON parse error in manifest: " + std::string(e.what()));
    }

    TerrainManifest manifest;

    manifest.schemaVersion = data.at("schemaVersion").get<int>();
    manifest.name          = data.at("name").get<std::string>();

    auto latLonArr = data.at("worldOriginLatLon");
    if (!latLonArr.is_array() || latLonArr.size() != 2)
    {
        throw std::runtime_error("Field 'worldOriginLatLon' must be a JSON array of 2 doubles.");
    }
    manifest.worldOriginLatLon.x = latLonArr[0].get<double>();
    manifest.worldOriginLatLon.y = latLonArr[1].get<double>();

    auto ul = data.at("tileBoundsUpperLeft");
    manifest.tileBoundsUpperLeft.row = ul.at("row").get<int>();
    manifest.tileBoundsUpperLeft.col = ul.at("col").get<int>();

    auto lr = data.at("tileBoundsLowerRight");
    manifest.tileBoundsLowerRight.row = lr.at("row").get<int>();
    manifest.tileBoundsLowerRight.col = lr.at("col").get<int>();

    manifest.tileDirectory = manifestPath.parent_path() / data.at("tileDirectory").get<std::string>(); // As seen from the manifest
    manifest.channels = data.at("channels").get<std::vector<std::string>>();

    return manifest;
}

// ---------------------------------------------------------------------
// Construction / destruction
// ---------------------------------------------------------------------

TerrainStreamer::TerrainStreamer(const std::filesystem::path& manifestPath)
    : m_manifest(TerrainManifest::loadFromFile(manifestPath))
{
    const size_t floatsPerTile = tileAllocFloatCount();
    const size_t slotCount     = WorldCoordinates::Square::kStreamerGridDim
                                * WorldCoordinates::Square::kStreamerGridDim;

    m_tileStorage.assign(floatsPerTile * slotCount, WorldCoordinates::Square::kNoDataHeight);
    m_slotRoads.assign(slotCount, Roads::none());
    m_slotWater.resize(slotCount);
    m_slotCover.resize(slotCount);

    m_slotHeightRanges.assign(slotCount, TileHeightRanges{});
    m_slotWorldCoord.assign(slotCount, TileCoord{});
    m_slotValid.assign(slotCount, false);

    using namespace WorldCoordinates::Square;
    constexpr int kTexSide = kTileResolution + kApronTexels;
    constexpr int kVisibleLayers = kVisibleGridDim * kVisibleGridDim;
    const size_t totalSubgridBytes = kVisibleLayers * floatsPerTile * sizeof(float);

    // 1. Heightfield Texture Array & PBO
    glGenTextures(1, &m_arrayTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_arrayTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R32F, kTexSide, kTexSide, kVisibleLayers,
                 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, 0); // Single mip level
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    m_packedSubgridData.resize(kVisibleLayers * floatsPerTile, kNoDataHeight);

    glGenBuffers(1, &m_pbo);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pbo);
    glBufferData(GL_PIXEL_UNPACK_BUFFER, totalSubgridBytes, nullptr, GL_STREAM_DRAW);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    // 2. Roads
    glGenTextures(1, &m_roadArrayTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_roadArrayTexture);
    for (int level = 0; level < Roads::LEVELS; ++level)
    {
        glTexImage3D(GL_TEXTURE_2D_ARRAY, level, GL_RG8, Roads::sideOf(level), Roads::sideOf(level), kVisibleLayers,
                     0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
    }
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, Roads::LEVELS - 1);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (GLEW_EXT_texture_filter_anisotropic) // Roads are mostly seen at a flat angle
    {
        float most = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(most, 8.0f));
    }

    // 3. Lakes and rivers
    glGenTextures(1, &m_waterArrayTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_waterArrayTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R32F, kTexSide, kTexSide, kVisibleLayers, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    // 4. What covers the land
    glGenTextures(1, &m_coverArrayTexture);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_coverArrayTexture);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8UI, kTexSide, kTexSide, kVisibleLayers, 0, GL_RED_INTEGER, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_LEVEL, 0);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_NEAREST); // Whole numbers allow nothing else
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);

    m_workerThread = std::thread(&TerrainStreamer::workerThreadMain, this);
}

TerrainStreamer::~TerrainStreamer()
{
    m_shutdownRequested = true;
    m_workerWakeCV.notify_all();

    if (m_workerThread.joinable())
    {
        m_workerThread.join();
    }

    if (m_arrayTexture != 0)     glDeleteTextures(1, &m_arrayTexture);
    if (m_pbo != 0)              glDeleteBuffers(1, &m_pbo);
    if (m_roadArrayTexture != 0) glDeleteTextures(1, &m_roadArrayTexture);
    if (m_waterArrayTexture != 0) glDeleteTextures(1, &m_waterArrayTexture);
    if (m_coverArrayTexture != 0) glDeleteTextures(1, &m_coverArrayTexture);
}

// ---------------------------------------------------------------------
// Frame Update Loop
// ---------------------------------------------------------------------

void TerrainStreamer::update(const sf::Vector2f& cameraWorldPos)
{
    // Non-blocking consumption of queued load results from worker thread
    drainCompletionQueue();

    if (m_slotValid.empty() || !m_gridInitialized)
    {
        initializeGrid(cameraWorldPos);
        return;
    }

    checkBoundaryCrossing(cameraWorldPos);
}

TileCoord TerrainStreamer::clampToWorldBounds(TileCoord coord) const
{
    coord.row = std::clamp(coord.row,
                           m_manifest.tileBoundsUpperLeft.row,
                           m_manifest.tileBoundsLowerRight.row);
    coord.col = std::clamp(coord.col,
                           m_manifest.tileBoundsUpperLeft.col,
                           m_manifest.tileBoundsLowerRight.col);
    return coord;
}

TileCoord TerrainStreamer::worldPosToAbsoluteTileCoord(const sf::Vector2f& cameraWorldPos) const
{
    TileCoord localTile = WorldCoordinates::Square::worldPosToTileCoord(cameraWorldPos);
    TileCoord geoTile;
    geoTile.row = m_manifest.tileBoundsUpperLeft.row + localTile.row;
    geoTile.col = m_manifest.tileBoundsUpperLeft.col + localTile.col;
    return geoTile;
}

void TerrainStreamer::initializeGrid(const sf::Vector2f& cameraWorldPos)
{
    m_centerTileCoord = clampToWorldBounds(worldPosToAbsoluteTileCoord(cameraWorldPos));

    int expectedLoads = 0;
    for (int row = m_centerTileCoord.row - kHalfWindow;
         row <= m_centerTileCoord.row + kHalfWindow; ++row)
    {
        for (int col = m_centerTileCoord.col - kHalfWindow;
             col <= m_centerTileCoord.col + kHalfWindow; ++col)
        {
            TileCoord target{row, col};
            int slot = WorldCoordinates::Square::slotIndexForTile(target);
            requestTileLoad(slot, target);
            expectedLoads++;
        }
    }

    // Wait until the worker thread has pushed all expected initial results into m_completionQueue
    {
        std::unique_lock<std::mutex> lock(m_completionQueueMutex);
        m_initialLoadCV.wait(lock, [this, expectedLoads]() {
            return static_cast<int>(m_completionQueue.size()) >= expectedLoads || m_shutdownRequested.load();
        });
    }

    // Now drain all completed items into CPU memory on the main thread
    drainCompletionQueue();

    m_gridInitialized  = true;
    m_subgridDirty      = true;
    m_roadSubgridDirty  = true;
    m_waterSubgridDirty = true;
    m_coverSubgridDirty = true;
    refreshActiveSliceUniforms();
}

void TerrainStreamer::checkBoundaryCrossing(const sf::Vector2f& cameraWorldPos)
{
    TileCoord newCenter = clampToWorldBounds(worldPosToAbsoluteTileCoord(cameraWorldPos));
    if (newCenter == m_centerTileCoord)
    {
        return;
    }

    auto isInWindow = [](TileCoord coord, TileCoord center) {
        return std::abs(coord.row - center.row) <= kHalfWindow &&
               std::abs(coord.col - center.col) <= kHalfWindow;
    };

    m_centerTileCoord = newCenter;

    for (int row = newCenter.row - kHalfWindow; row <= newCenter.row + kHalfWindow; ++row)
    {
        for (int col = newCenter.col - kHalfWindow; col <= newCenter.col + kHalfWindow; ++col)
        {
            TileCoord target{row, col};
            int slot = WorldCoordinates::Square::slotIndexForTile(target);

            // Re-request tile if slot doesn't match new target coordinates
            if (m_slotWorldCoord[slot] != target || !m_slotValid[slot])
            {
                m_slotValid[slot] = false;
                requestTileLoad(slot, target);
            }
        }
    }

    refreshActiveSliceUniforms();
    m_subgridDirty      = true;
    m_roadSubgridDirty  = true;
    m_waterSubgridDirty = true;
    m_coverSubgridDirty = true;
}

bool TerrainStreamer::loadTileFromDisk(const TerrainManifest& manifest,
                                       TileCoord coord,
                                       float* outHeightBuffer,
                                       Roads::Tile& outRoads,
                                       std::vector<float>& outWater,
                                       std::vector<std::uint8_t>& outCover)
{
    using namespace WorldCoordinates::Square;
    
    const size_t floatsPerTile =
        static_cast<size_t>(kTileResolution + kApronTexels) *
        static_cast<size_t>(kTileResolution + kApronTexels);
    const size_t bytesPerTile = floatsPerTile * sizeof(float);

    std::fill_n(outHeightBuffer, floatsPerTile, kNoDataHeight);
    outRoads = Roads::none();

    std::string heightFileName = "tile_" + std::to_string(coord.row) + "_" + std::to_string(coord.col) + ".bin";
    std::filesystem::path heightPath = manifest.tileDirectory / heightFileName;

    if (std::filesystem::exists(heightPath))
    {
        std::ifstream file(heightPath, std::ios::binary);
        if (file.is_open())
        {
            file.read(reinterpret_cast<char*>(outHeightBuffer), bytesPerTile);
        }
    }

    if (manifest.hasChannel("roads"))
    {
        outRoads = Roads::load(manifest.tileDirectory
                               / ("road_" + std::to_string(coord.row) + "_" + std::to_string(coord.col) + ".bin"));
    }

    // Most tiles have none, and then no file either
    outWater.clear();
    const std::filesystem::path waterPath = manifest.tileDirectory
        / ("water_" + std::to_string(coord.row) + "_" + std::to_string(coord.col) + ".bin");
    std::error_code error;
    if (manifest.hasChannel("water") && std::filesystem::file_size(waterPath, error) == bytesPerTile && !error)
    {
        outWater.resize(floatsPerTile);
        std::ifstream file(waterPath, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(outWater.data()), bytesPerTile)) outWater.clear();
    }

    outCover.clear();
    const std::filesystem::path coverPath = manifest.tileDirectory
        / ("cover_" + std::to_string(coord.row) + "_" + std::to_string(coord.col) + ".bin");
    if (manifest.hasChannel("cover") && std::filesystem::file_size(coverPath, error) == floatsPerTile && !error)
    {
        outCover.resize(floatsPerTile);
        std::ifstream file(coverPath, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(outCover.data()), floatsPerTile)) outCover.clear();
    }

    return true;
}

// ---------------------------------------------------------------------
// Threading & Queue Processing
// ---------------------------------------------------------------------

void TerrainStreamer::requestTileLoad(int slotIndex, TileCoord coord)
{
    {
        std::lock_guard<std::mutex> lock(m_requestQueueMutex);
        m_requestQueue.push(LoadRequest{slotIndex, coord});
    }
    m_workerWakeCV.notify_one();
}

void TerrainStreamer::workerThreadMain()
{
    const size_t floatsPerTile = tileAllocFloatCount();

    while (true)
    {
        LoadRequest request{};
        {
            std::unique_lock<std::mutex> lock(m_requestQueueMutex);
            m_workerWakeCV.wait(lock, [this] {
                return m_shutdownRequested.load() || !m_requestQueue.empty();
            });

            if (m_shutdownRequested.load() && m_requestQueue.empty())
            {
                return;
            }

            request = m_requestQueue.front();
            m_requestQueue.pop();
        }

        LoadResult result;
        result.slotIndex = request.slotIndex;
        result.coord     = request.coord;
        result.heightBuffer.resize(floatsPerTile);

        result.success = loadTileFromDisk(m_manifest,
                                           request.coord,
                                           result.heightBuffer.data(),
                                           result.roads,
                                           result.water,
                                           result.cover);
        result.heightRanges = computeHeightRanges(result.heightBuffer.data());

        {
            std::lock_guard<std::mutex> lock(m_completionQueueMutex);
            m_completionQueue.push(std::move(result));
        }
        
        // Signal the main thread (used during initializeGrid startup wait)
        m_initialLoadCV.notify_one();
    }
}

void TerrainStreamer::drainCompletionQueue()
{
    const size_t floatsPerTile = tileAllocFloatCount();
    const size_t bytesPerTile  = floatsPerTile * sizeof(float);

    bool processedAny = false;
    while (true)
    {
        LoadResult result{};
        {
            std::lock_guard<std::mutex> lock(m_completionQueueMutex);
            if (m_completionQueue.empty())
            {
                break;
            }

            result = std::move(m_completionQueue.front());
            m_completionQueue.pop();
        }

        std::memcpy(slotData(result.slotIndex), result.heightBuffer.data(), bytesPerTile);
        m_slotRoads[result.slotIndex] = std::move(result.roads);
        m_slotWater[result.slotIndex] = std::move(result.water);
        m_slotCover[result.slotIndex] = std::move(result.cover);

        m_slotHeightRanges[result.slotIndex] = result.heightRanges;
        m_slotWorldCoord[result.slotIndex] = result.coord;
        m_slotValid[result.slotIndex]      = result.success;

        m_subgridDirty     = true;
        m_roadSubgridDirty = true;
        m_waterSubgridDirty = true;
        m_coverSubgridDirty = true;
        processedAny       = true;
    }

    if (processedAny)
    {
        refreshActiveSliceUniforms(); // Or tiles that come late stay hidden until the next edge is crossed
        m_initialLoadCV.notify_all();
    }
}

// ---------------------------------------------------------------------
// Slot storage & Texture Helpers
// ---------------------------------------------------------------------

const float* TerrainStreamer::getTileData(TileCoord coord) const
{
    const int slot = WorldCoordinates::Square::slotIndexForTile(coord);
    if (m_slotValid[slot] && m_slotWorldCoord[slot] == coord)
    {
        return slotData(slot);
    }
    return nullptr;
}

const std::uint8_t* TerrainStreamer::getRoadData(TileCoord coord) const
{
    const int slot = WorldCoordinates::Square::slotIndexForTile(coord);
    if (m_slotValid[slot] && m_slotWorldCoord[slot] == coord)
    {
        return m_slotRoads[slot].data();
    }
    return nullptr;
}

const float* TerrainStreamer::getWaterData(TileCoord coord) const
{
    const int slot = WorldCoordinates::Square::slotIndexForTile(coord);
    if (m_slotValid[slot] && m_slotWorldCoord[slot] == coord && !m_slotWater[slot].empty())
    {
        return m_slotWater[slot].data();
    }
    return nullptr;
}

const std::uint8_t* TerrainStreamer::getCoverData(TileCoord coord) const
{
    const int slot = WorldCoordinates::Square::slotIndexForTile(coord);
    if (m_slotValid[slot] && m_slotWorldCoord[slot] == coord && !m_slotCover[slot].empty())
    {
        return m_slotCover[slot].data();
    }
    return nullptr;
}

TileCoord TerrainStreamer::getOriginTile() const
{
    return m_manifest.tileBoundsUpperLeft;
}

size_t TerrainStreamer::tileAllocFloatCount() const
{
    using namespace WorldCoordinates::Square;
    return static_cast<size_t>(kTileResolution + kApronTexels) *
           static_cast<size_t>(kTileResolution + kApronTexels);
}

float* TerrainStreamer::slotData(int slotIndex)
{
    return m_tileStorage.data() + static_cast<size_t>(slotIndex) * tileAllocFloatCount();
}

const float* TerrainStreamer::slotData(int slotIndex) const
{
    return m_tileStorage.data() + static_cast<size_t>(slotIndex) * tileAllocFloatCount();
}

TerrainStreamer::ActiveSubgrid TerrainStreamer::getActiveSubgrid() const
{
    using namespace WorldCoordinates::Square;
    constexpr int kHalfVisible = kVisibleGridDim / 2;

    ActiveSubgrid subgrid{};
    int i = 0;
    for (int row = m_centerTileCoord.row - kHalfVisible;
         row <= m_centerTileCoord.row + kHalfVisible; ++row)
    {
        for (int col = m_centerTileCoord.col - kHalfVisible;
             col <= m_centerTileCoord.col + kHalfVisible; ++col, ++i)
        {
            const TileCoord coord{row, col};
            const int slot = slotIndexForTile(coord);

            ActiveTileSlice& slice = subgrid[i];
            slice.coord = coord;

            if (m_slotValid[slot] && m_slotWorldCoord[slot] == coord)
            {
                slice.heightData = slotData(slot);
                slice.valid      = true;
            }
        }
    }
    return subgrid;
}

const std::array<GLint, 81>& TerrainStreamer::getActiveSliceUniforms() const
{
    return m_activeSliceUniforms;
}

void TerrainStreamer::refreshActiveSliceUniforms()
{
    using namespace WorldCoordinates::Square;
    constexpr int kHalfVisible = kVisibleGridDim / 2;

    int i = 0;
    for (int row = m_centerTileCoord.row - kHalfVisible;
         row <= m_centerTileCoord.row + kHalfVisible; ++row)
    {
        for (int col = m_centerTileCoord.col - kHalfVisible;
             col <= m_centerTileCoord.col + kHalfVisible; ++col, ++i)
        {
            const TileCoord coord{row, col};
            const int slot = slotIndexForTile(coord);
            const bool valid = m_slotValid[slot] && m_slotWorldCoord[slot] == coord;
            m_activeSliceUniforms[i] = valid ? 1 : 0;
        }
    }
}

GLuint TerrainStreamer::getOrUploadArrayTexture()
{
    if (!m_subgridDirty)
    {
        return m_arrayTexture;
    }

    using namespace WorldCoordinates::Square;
    constexpr int kTexSide = kTileResolution + kApronTexels;
    const size_t floatsPerTile = tileAllocFloatCount();
    const size_t bytesPerTile  = floatsPerTile * sizeof(float);
    static const std::vector<float> kNoDataTile(floatsPerTile, kNoDataHeight);

    const ActiveSubgrid subgrid = getActiveSubgrid();

    for (int layer = 0; layer < static_cast<int>(subgrid.size()); ++layer)
    {
        const ActiveTileSlice& slice = subgrid[layer];
        const float* src = (slice.valid && slice.heightData) ? slice.heightData : kNoDataTile.data();

        float* dst = m_packedSubgridData.data() + (layer * floatsPerTile);
        std::memcpy(dst, src, bytesPerTile);
    }

    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pbo);
    glBufferData(GL_PIXEL_UNPACK_BUFFER, m_packedSubgridData.size() * sizeof(float), m_packedSubgridData.data(), GL_STREAM_DRAW);

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_arrayTexture);
    glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0,
                    0, 0, 0,
                    kTexSide, kTexSide, subgrid.size(),
                    GL_RED, GL_FLOAT, nullptr);

    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    m_subgridDirty = false;
    return m_arrayTexture;
}

int TerrainStreamer::lastingLayerOf(TileCoord coord) const
{
    using namespace WorldCoordinates::Square;
    const auto wrapped = [](int i) { return ((i % kVisibleGridDim) + kVisibleGridDim) % kVisibleGridDim; };
    return wrapped(coord.row - m_manifest.tileBoundsUpperLeft.row) * kVisibleGridDim
         + wrapped(coord.col - m_manifest.tileBoundsUpperLeft.col);
}

GLuint TerrainStreamer::getOrUploadWaterArrayTexture()
{
    if (!m_waterSubgridDirty) return m_waterArrayTexture;
    m_waterSubgridDirty = false;

    using namespace WorldCoordinates::Square;
    constexpr int kTexSide = kTileResolution + kApronTexels;
    static const std::vector<float> kDry(tileAllocFloatCount(), kNoWater);

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_waterArrayTexture);
    for (const ActiveTileSlice& slice : getActiveSubgrid())
    {
        const int layer = lastingLayerOf(slice.coord);
        if (!slice.valid || m_waterLayers[layer] == slice.coord) continue;
        m_waterLayers[layer] = slice.coord;
        const float* water = getWaterData(slice.coord);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, kTexSide, kTexSide, 1, GL_RED, GL_FLOAT, water ? water : kDry.data());
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return m_waterArrayTexture;
}

GLuint TerrainStreamer::getOrUploadCoverArrayTexture()
{
    if (!m_coverSubgridDirty) return m_coverArrayTexture;
    m_coverSubgridDirty = false;

    using namespace WorldCoordinates::Square;
    constexpr int kTexSide = kTileResolution + kApronTexels;
    static const std::vector<std::uint8_t> kUnknown(tileAllocFloatCount(), 0);

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_coverArrayTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // A row has an odd number of bytes
    for (const ActiveTileSlice& slice : getActiveSubgrid())
    {
        const int layer = lastingLayerOf(slice.coord);
        if (!slice.valid || m_coverLayers[layer] == slice.coord) continue;
        m_coverLayers[layer] = slice.coord;
        const std::uint8_t* cover = getCoverData(slice.coord);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, kTexSide, kTexSide, 1, GL_RED_INTEGER, GL_UNSIGNED_BYTE, cover ? cover : kUnknown.data());
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return m_coverArrayTexture;
}

GLuint TerrainStreamer::getOrUploadRoadArrayTexture()
{
    if (!m_roadSubgridDirty) return m_roadArrayTexture;
    m_roadSubgridDirty = false;

    using namespace WorldCoordinates::Square;

    glBindTexture(GL_TEXTURE_2D_ARRAY, m_roadArrayTexture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (const ActiveTileSlice& slice : getActiveSubgrid())
    {
        const int layer = lastingLayerOf(slice.coord);
        if (!slice.valid || m_roadLayers[layer] == slice.coord) continue;
        m_roadLayers[layer] = slice.coord;

        const std::uint8_t* texels = m_slotRoads[slotIndexForTile(slice.coord)].data();
        for (int level = 0; level < Roads::LEVELS; ++level)
        {
            const int side = Roads::sideOf(level);
            glTexSubImage3D(GL_TEXTURE_2D_ARRAY, level, 0, 0, layer, side, side, 1, GL_RG, GL_UNSIGNED_BYTE, texels);
            texels += 2 * side * side;
        }
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return m_roadArrayTexture;
}

TerrainStreamer::TileHeightRanges TerrainStreamer::computeHeightRanges(const float* heights)
{
    using namespace WorldCoordinates::Square;
    constexpr int kTexSide      = kTileResolution + kApronTexels;
    constexpr int kSectionTexels = kTileResolution / kHeightRangesPerTile;

    TileHeightRanges ranges{};
    for (int i = 0; i < static_cast<int>(ranges.size()); ++i)
    {
        const int firstRow = (i / kHeightRangesPerTile) * kSectionTexels;
        const int firstCol = (i % kHeightRangesPerTile) * kSectionTexels;

        HeightRange& range = ranges[i];
        range.min = range.max = heights[firstRow * kTexSide + firstCol];
        for (int row = firstRow; row <= firstRow + kSectionTexels; ++row)
        {
            const float* begin = heights + row * kTexSide + firstCol;
            const auto [low, high] = std::minmax_element(begin, begin + kSectionTexels + 1);
            range.min = std::min(range.min, *low);
            range.max = std::max(range.max, *high);
        }
    }
    return ranges;
}

TerrainStreamer::HeightRange TerrainStreamer::getVisibleHeightRange(int row, int col) const
{
    using namespace WorldCoordinates::Square;
    constexpr int kHalfVisible = kVisibleGridDim / 2;

    const TileCoord coord{ m_centerTileCoord.row - kHalfVisible + row / kHeightRangesPerTile,
                           m_centerTileCoord.col - kHalfVisible + col / kHeightRangesPerTile };
    const int slot = slotIndexForTile(coord);
    if (!m_slotValid[slot] || m_slotWorldCoord[slot] != coord)
    {
        return { kNoDataHeight, kNoDataHeight };
    }
    return m_slotHeightRanges[slot][(row % kHeightRangesPerTile) * kHeightRangesPerTile
                                    + col % kHeightRangesPerTile];
}

sf::Vector2f TerrainStreamer::getVisibleGridWorldOrigin() const
{
    using namespace WorldCoordinates::Square;
    constexpr int kHalfVisible = kVisibleGridDim / 2;

    const TileCoord absoluteOrigin{ m_centerTileCoord.row - kHalfVisible,
                                     m_centerTileCoord.col - kHalfVisible };
    const TileCoord localOrigin{ absoluteOrigin.row - m_manifest.tileBoundsUpperLeft.row,
                                  absoluteOrigin.col - m_manifest.tileBoundsUpperLeft.col };

    constexpr float kTileSizeM = kTexelSizeM * kTileResolution;
    return sf::Vector2f(localOrigin.col * kTileSizeM, localOrigin.row * kTileSizeM);
}