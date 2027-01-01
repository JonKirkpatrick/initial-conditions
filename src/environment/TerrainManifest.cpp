#include "environment/TerrainManifest.h"
#include "environment/Roads.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace fs = std::filesystem;
using WorldCoordinates::Square::TileCoord;
using json = nlohmann::json;

namespace {

constexpr std::size_t SIDE = WorldCoordinates::Square::kTileResolution + WorldCoordinates::Square::kApronTexels;
constexpr std::size_t MOST_INFO = 1 << 20, MOST_RIBBONS = 1 << 28; // Bytes

std::string readWhole(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open()) throw std::runtime_error("Failed to open terrain manifest file: " + path.string());
    return { std::istreambuf_iterator<char>(file), {} };
}

} // namespace

const TerrainChannel TerrainChannel::HEIGHT{ "height", "tile", "HGHT", SIDE * SIDE * sizeof(float), RegionPacking::Numbers };
const TerrainChannel TerrainChannel::ROADS{ "roads", "road", "ROAD", 2u * Roads::SIDE * Roads::SIDE, RegionPacking::Deflated };
const TerrainChannel TerrainChannel::WATER{ "water", "water", "WATR", SIDE * SIDE * sizeof(float), RegionPacking::Deflated };
const TerrainChannel TerrainChannel::COVER{ "cover", "cover", "COVR", SIDE * SIDE, RegionPacking::Deflated };
const std::array<const TerrainChannel*, 4> TerrainChannel::ALL{ &HEIGHT, &ROADS, &WATER, &COVER };

TerrainManifest TerrainManifest::loadFromFile(const fs::path& path)
{
    TerrainManifest manifest;
    try
    {
        json data;
        if (RegionFile::isOne(path))
        {
            manifest.region = std::make_shared<const RegionFile>(path);
            data = json::parse(manifest.region->readText({ "INFO" }, MOST_INFO)).at("land");
        }
        else
        {
            data = json::parse(readWhole(path));
            manifest.schemaVersion = data.at("schemaVersion").get<int>();
            manifest.tileDirectory = path.parent_path() / data.at("tileDirectory").get<std::string>(); // As seen from the manifest
        }
        manifest.name = data.at("name").get<std::string>();

        const auto origin = data.at("worldOriginLatLon").get<std::array<double, 2>>();
        if (!(std::abs(origin[0]) <= 90.0 && std::abs(origin[1]) <= 180.0)) throw std::runtime_error("it is nowhere on the globe");
        manifest.worldOriginLatLon = { origin[0], origin[1] };

        const auto corner = [&](const char* which) { return TileCoord{ data.at(which).at("row").get<int>(), data.at(which).at("col").get<int>() }; };
        manifest.tileBoundsUpperLeft  = corner("tileBoundsUpperLeft");
        manifest.tileBoundsLowerRight = corner("tileBoundsLowerRight");
        constexpr int FURTHEST = 100000, LARGEST = 1000; // Tiles
        const auto isSound = [&](int first, int last) { return std::abs(first) <= FURTHEST && last >= first && std::abs(last) <= FURTHEST && last - first < LARGEST; };
        if (!isSound(manifest.tileBoundsUpperLeft.row, manifest.tileBoundsLowerRight.row)
            || !isSound(manifest.tileBoundsUpperLeft.col, manifest.tileBoundsLowerRight.col)) throw std::runtime_error("the bounds of its tiles make no sense");

        manifest.channels = data.at("channels").get<std::vector<std::string>>();
    }
    catch (const std::exception& error) { throw std::runtime_error("Terrain of " + path.string() + ": " + error.what()); }
    return manifest;
}

bool TerrainManifest::hasChannel(const std::string& channelName) const { return std::ranges::find(channels, channelName) != channels.end(); }

std::vector<std::uint8_t> TerrainManifest::readTile(const TerrainChannel& channel, TileCoord tile) const
{
    if (!hasChannel(channel.name)) return {};
    if (region)
    {
        try
        {
            auto bytes = region->read({ channel.part, tile.row, tile.col }, channel.bytes);
            if (bytes && bytes->size() == channel.bytes) return std::move(*bytes);
        }
        catch (const std::exception& error) { std::cerr << error.what() << std::endl; }
        return {};
    }
    const fs::path  path = tileDirectory / std::format("{}_{}_{}.bin", channel.prefix, tile.row, tile.col);
    std::error_code error;
    if (fs::file_size(path, error) != channel.bytes || error) return {};
    std::vector<std::uint8_t> bytes(channel.bytes);
    std::ifstream file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) return {};
    return bytes;
}

std::vector<float> TerrainManifest::readHeights(const TerrainChannel& channel, TileCoord tile) const
{
    const std::vector<std::uint8_t> bytes = readTile(channel, tile);
    std::vector<float> heights(bytes.size() / sizeof(float));
    if (!heights.empty()) std::memcpy(heights.data(), bytes.data(), bytes.size());
    constexpr float HIGHEST = 20000.0f; // Metres. Also keeps out what is no number
    if (!std::ranges::all_of(heights, [](float height) { return std::abs(height) < HIGHEST; }))
    {
        std::cerr << name << ": the " << channel.name << " of tile " << tile.row << " " << tile.col << " makes no sense" << std::endl;
        return {};
    }
    return heights;
}

std::string ribbonsOf(const fs::path& path)
{
    try
    {
        if (!RegionFile::isOne(path)) return readWhole(path);
        const RegionFile region(path);
        return region.has({ "RIBN" }) ? region.readText({ "RIBN" }, MOST_RIBBONS) : std::string();
    }
    catch (const std::exception& error) { std::cerr << error.what() << std::endl; }
    return {};
}
