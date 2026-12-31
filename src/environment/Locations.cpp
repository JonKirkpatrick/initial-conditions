#include "environment/Locations.h"
#include "core/WorldCoordinates.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>

namespace fs = std::filesystem;

// -------------------------------------------------------------------------
// Regions
// -------------------------------------------------------------------------

glm::dvec2 Region::metresPerDegree(double latitude)
{
    constexpr double A = 6378137.0, E2 = 0.00669437999014;
    const double phi = glm::radians(latitude), curve = 1.0 - E2 * std::sin(phi) * std::sin(phi);
    return { glm::radians(A * (1.0 - E2) / std::pow(curve, 1.5)), glm::radians(A * std::cos(phi) / std::sqrt(curve)) };
}

double Region::scaleLatitude() const
{
    constexpr double METRES_PER_DEGREE = 111320.0; // Close enough for this, and what Landfall takes
    return north - rows * TILE / 2.0 / METRES_PER_DEGREE;
}

std::array<double, 4> Region::outline() const
{
    const glm::dvec2 metres = metresPerDegree(scaleLatitude());
    return { north, west, north - rows * TILE / metres.x, west + cols * TILE / metres.y };
}

std::string Region::problem() const
{
    if (rows < SMALLEST || cols < SMALLEST || rows > LARGEST || cols > LARGEST)
        return std::format("It can have {} to {} tiles along a side.", SMALLEST, LARGEST);
    if (!(north < 84.0 && north > -84.0)) return "That is too close to a pole.";
    if (!(west >= -180.0 && outline()[3] <= 180.0)) return "It can't go over the edge of the map.";
    if (name.empty()) return "It needs a name with a few plain letters in it.";
    return {};
}

std::string Region::recipe() const
{
    return std::format("name = \"{}\"\n\n[frame]\nnorth = {:.6f}\nwest = {:.6f}\nscale_latitude = {:.6f}\n\n"
                       "[tiles]\nrows = [0, {}]\ncols = [0, {}]\n", name, north, west, scaleLatitude(), rows - 1, cols - 1);
}

// -------------------------------------------------------------------------
// The list
// -------------------------------------------------------------------------

namespace {

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

/// Writes beside the old file, and only then takes its place.
void writeWhole(const fs::path& path, const std::string& text)
{
    const fs::path fresh = path.string() + ".new";
    {
        std::ofstream file(fresh, std::ios::binary);
        file << text;
        if (!file.flush()) throw std::runtime_error("Could not write " + fresh.string());
    }
    fs::rename(fresh, path);
}

nlohmann::json readList(const fs::path& path)
{
    std::ifstream file(path);
    if (!file.is_open()) return nlohmann::json::array();
    nlohmann::json list = nlohmann::json::parse(file, nullptr, false);
    if (list.is_array()) return list;
    std::cerr << path.string() << " is not a list of locations" << std::endl;
    return nullptr;
}

} // namespace

Locations::Locations(fs::path shipped, fs::path folder)
    : m_shipped(std::move(shipped))
    , m_folder(std::move(folder))
{
    load();
}

void Locations::load()
{
    m_all.clear();
    for (const fs::path& path : { m_shipped, m_folder / "manifest.json" })
    {
        const nlohmann::json list = readList(path);
        if (!list.is_array()) continue;
        for (const nlohmann::json& entry : list)
        {
            try
            {
                Location one{ .name = entry.at("name"), .title = entry.at("title"), .level = entry.at("level"),
                              .rows = entry.value("rows", 0), .cols = entry.value("cols", 0), .outline = entry.value("outline", std::array<double, 4>{}) };
                const std::string terrain = entry.at("terrain");
                std::error_code error;
                if (!fs::exists(one.level, error) || !fs::exists(terrain, error))
                    std::cerr << path.string() << ": the files of " << one.title << " are gone" << std::endl;
                else if (!isTaken(one.name)) m_all.push_back(std::move(one));
            }
            catch (const nlohmann::json::exception& error) { std::cerr << path.string() << ": " << error.what() << std::endl; }
        }
    }
}

bool Locations::isTaken(const std::string& name) const
{
    return std::ranges::any_of(m_all, [&](const Location& one) { return lower(one.name) == lower(name); });
}

fs::path Locations::recipePath(const Region& region) const { return m_folder / "regions" / (lower(region.name) + ".toml"); }

fs::path Locations::terrainPath(const Region& region) const
{
    return m_folder / "tiles" / region.name / (lower(region.name) + "_manifest.json");
}

void Locations::add(const Region& region, const std::string& level)
{
    const fs::path manifest = m_folder / "manifest.json", levelPath = m_folder / (region.name + ".txt");
    nlohmann::json list = readList(manifest);
    if (!list.is_array()) throw std::runtime_error(manifest.string() + " can't be read, so nothing was added to it");

    // An entry whose files were gone makes room for the new one
    nlohmann::json kept = nlohmann::json::array();
    for (const nlohmann::json& entry : list)
        if (!entry.is_object() || lower(entry.value("name", "")) != lower(region.name)) kept.push_back(entry);
    kept.push_back({ { "name", region.name }, { "title", region.title }, { "level", levelPath.generic_string() },
                     { "terrain", terrainPath(region).generic_string() }, { "rows", region.rows }, { "cols", region.cols },
                     { "outline", region.outline() } });

    writeWhole(levelPath, level);
    writeWhole(manifest, kept.dump(4, ' ', false, nlohmann::json::error_handler_t::replace) + "\n");
    load();
}

std::string Locations::nameFor(const std::string& title)
{
    // Letters with accents from U+00C0 to U+017F, by the plain one they come from. A dot stands for none
    static constexpr std::string_view PLAIN =
        "AAAAAAACEEEEIIIIDNOOOOO.OUUUUYTsaaaaaaaceeeeiiiidnooooo.ouuuuyty"
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    constexpr std::size_t LONGEST = 40; // Landfall takes no more

    std::string name;
    for (std::size_t i = 0; i < title.size() && name.size() < LONGEST; ++i)
    {
        const auto c = static_cast<unsigned char>(title[i]);
        if (c < 0x80)
        {
            if (std::isalnum(c)) name += static_cast<char>(c);
        }
        else if (c >= 0xC3 && c <= 0xC5 && i + 1 < title.size())
        {
            const std::size_t at = ((c & 0x1Fu) << 6 | (static_cast<unsigned char>(title[++i]) & 0x3Fu)) - 0xC0u;
            if (at < PLAIN.size() && PLAIN[at] != '.') name += PLAIN[at];
        }
    }
    if (!name.empty() && std::isdigit(static_cast<unsigned char>(name[0]))) name = ("Place" + name).substr(0, LONGEST);
    return name;
}

// -------------------------------------------------------------------------
// Where to begin
// -------------------------------------------------------------------------

namespace {

constexpr int   SIDE  = WorldCoordinates::Square::kTileResolution + WorldCoordinates::Square::kApronTexels;
constexpr float TEXEL = WorldCoordinates::Square::kTexelSizeM;
constexpr float NO_WATER = -1000.0f; // As in the tiles

/// One tile, as far as it matters for standing in it.
struct Ground
{
    std::vector<float>        height, water;
    std::vector<std::uint8_t> roads; // Twice as fine, two bytes each

    float heightAt(int x, int z) const { return height[z * SIDE + x]; }
    float waterAt(int x, int z) const { return std::max(water.empty() ? NO_WATER : water[z * SIDE + x], 0.0f); }
    float depthAt(int x, int z) const { return waterAt(x, z) - heightAt(x, z); }
    float toRoad(int x, int z) const
    {
        constexpr int   ROAD_SIDE = 2 * (SIDE - 1) + 1;
        constexpr float RANGE     = 8.0f; // As in Roads.h
        return roads.empty() ? RANGE : roads[2 * (2 * z * ROAD_SIDE + 2 * x)] / 255.0f * 2.0f * RANGE - RANGE;
    }
};

template <typename T>
std::vector<T> readTile(const fs::path& path, std::size_t count)
{
    std::vector<T> values(count);
    std::ifstream  file(path, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(values.data()), static_cast<std::streamsize>(count * sizeof(T)))) values.clear();
    return values;
}

} // namespace

std::optional<StartPlace> findStart(const fs::path& terrain)
{
    std::ifstream file(terrain);
    const nlohmann::json manifest = nlohmann::json::parse(file);
    const auto bound = [&](const char* corner, const char* way) { return manifest.at(corner).at(way).get<int>(); };
    const int  top = bound("tileBoundsUpperLeft", "row"), left = bound("tileBoundsUpperLeft", "col");
    const int  rows = bound("tileBoundsLowerRight", "row") - top + 1, cols = bound("tileBoundsLowerRight", "col") - left + 1;
    const fs::path folder = terrain.parent_path() / manifest.at("tileDirectory").get<std::string>();
    const glm::vec2 middle = glm::vec2(cols, rows) * 0.5f;

    // From the middle outwards
    std::vector<glm::ivec2> order;
    for (int row = 0; row < rows; ++row)
        for (int col = 0; col < cols; ++col) order.emplace_back(col, row);
    const auto away = [&](glm::ivec2 tile) { return glm::distance(glm::vec2(tile) + 0.5f, middle); };
    std::ranges::stable_sort(order, {}, away);

    constexpr float SHORE_WITHIN = 5.0f;   // Tiles further than the nearest good land. A walk to the sea is fine, an expedition is not
    constexpr int   STEP = 3, AROUND = 4;  // Texels
    constexpr int   WAYS = 16;
    constexpr float LOWEST = 1.2f, HIGHEST_BY_WATER = 14.0f, STEEPEST = 2.6f; // Metres. The last one within AROUND texels
    constexpr float OFF_ROAD = 6.0f, DEEP = 1.0f;

    std::optional<StartPlace> inland;
    float inlandTile = 0.0f;
    for (const glm::ivec2 tile : order)
    {
        if (inland && away(tile) > inlandTile + SHORE_WITHIN) break;
        const std::string at = std::format("_{}_{}.bin", top + tile.y, left + tile.x);
        const std::size_t texels = SIDE * SIDE, roadTexels = 2 * (2 * SIDE - 1) * (2 * SIDE - 1);
        const Ground ground{ readTile<float>(folder / ("tile" + at), texels), readTile<float>(folder / ("water" + at), texels),
                             readTile<std::uint8_t>(folder / ("road" + at), roadTexels) };
        if (ground.height.empty()) continue;

        const glm::vec2 corner = glm::vec2(tile) * static_cast<float>((SIDE - 1)) * TEXEL;
        const glm::vec2 centre = middle * static_cast<float>((SIDE - 1)) * TEXEL;
        std::optional<StartPlace> best, bestInland;
        float bestScore = std::numeric_limits<float>::max(), bestInlandScore = bestScore;
        for (int z = AROUND; z < SIDE - AROUND; z += STEP)
            for (int x = AROUND; x < SIDE - AROUND; x += STEP)
            {
                const float height = ground.heightAt(x, z);
                if (-ground.depthAt(x, z) < LOWEST || ground.toRoad(x, z) < OFF_ROAD) continue;
                float lowest = height, highest = height;
                bool  isDry = true;
                for (int dz = -AROUND; dz <= AROUND; dz += 2)
                    for (int dx = -AROUND; dx <= AROUND; dx += 2)
                    {
                        const float h = ground.heightAt(x + dx, z + dz);
                        lowest = std::min(lowest, h), highest = std::max(highest, h);
                        isDry &= dx * dx + dz * dz > 8 || ground.depthAt(x + dx, z + dz) < 0.0f;
                    }
                if (!isDry) continue;
                const glm::vec2 place = corner + glm::vec2(x, z) * TEXEL;
                const float     steep = highest - lowest;
                const float     score = steep + glm::distance(place, centre) * 0.002f;
                if (steep < STEEPEST && score < bestInlandScore) bestInlandScore = score, bestInland = StartPlace{ place, {} };

                // By the water the ground may fall towards it. The nearest that is deep enough counts, and it should go on behind
                if (steep > 2.0f * STEEPEST || -ground.depthAt(x, z) > HIGHEST_BY_WATER) continue;
                constexpr int NEAREST = 4, FURTHEST = 18, BEHIND = 6; // Texels
                for (int reach = NEAREST; reach <= FURTHEST; ++reach)
                {
                    bool found = false;
                    for (int i = 0; i < WAYS && !found; ++i)
                    {
                        const float angle = glm::two_pi<float>() * static_cast<float>(i) / WAYS;
                        const auto  isDeep = [&](int far)
                        {
                            const int sx = x + static_cast<int>(std::lround(std::cos(angle) * far)), sz = z + static_cast<int>(std::lround(std::sin(angle) * far));
                            return sx >= 0 && sz >= 0 && sx < SIDE && sz < SIDE && ground.depthAt(sx, sz) > DEEP;
                        };
                        if (!isDeep(reach) || !isDeep(reach + BEHIND / 2) || !isDeep(reach + BEHIND)) continue;
                        found = true;
                        const float shoreScore = score + 0.15f * static_cast<float>(reach);
                        if (shoreScore < bestScore)
                        {
                            bestScore = shoreScore;
                            best = StartPlace{ place, place + glm::vec2(std::cos(angle), std::sin(angle)) * (static_cast<float>(reach) * TEXEL) };
                        }
                    }
                    if (found) break;
                }
            }
        if (best) return best;
        if (bestInland && !inland) inland = bestInland, inlandTile = away(tile);
    }
    return inland;
}

std::string levelFor(const std::string& pattern, const fs::path& terrain, const Region& region, const StartPlace& start)
{
    const sf::Vector2i hex = WorldCoordinates::Hex::worldToHex(start.place.x, start.place.y);
    const glm::vec2 ahead = start.water ? glm::normalize(*start.water - start.place) : glm::vec2(0.0f, -1.0f), side(-ahead.y, ahead.x);
    const float facing = glm::degrees(std::atan2(ahead.x, -ahead.y));

    std::uint32_t seed = 2166136261u; // Always the same for the same name, so that a location made again has the same plants
    for (const unsigned char c : region.name) seed = (seed ^ c) * 16777619u;

    // The vehicles look for room around where they are put
    const auto parked = [](const char* kind, glm::vec2 offset, float yaw) { return std::format("{} {:.0f} {:.0f} {:.0f}\n", kind, offset.x, offset.y, yaw); };
    std::string vehicles = parked("Walker", side * 8.0f, 150.0f) + parked("Buggy", -side * 9.0f, 200.0f) + parked("Biplane", side * 22.0f - ahead * 14.0f, 90.0f);
    if (start.water) vehicles += parked("Watercraft", *start.water - start.place, -facing);

    std::string level = pattern;
    const auto fill = [&](std::string_view what, const std::string& with)
    {
        for (std::size_t at; (at = level.find(what)) != std::string::npos;) level.replace(at, what.size(), with);
    };
    fill("{terrain}", terrain.generic_string());
    fill("{seed}", std::to_string(seed % 100000u));
    fill("{place}", std::format("{} {}", hex.x, hex.y));
    fill("{facing}", std::format("{:.0f}", facing));
    fill("{vehicles}", vehicles);
    return level;
}
