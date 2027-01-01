#include "environment/RegionInfo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <format>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string_view>

using json = nlohmann::json;

namespace {

constexpr std::size_t MOST_INFO = 1 << 20, MOST_LEVEL = 1 << 16; // Bytes

/// Text from a file for the screen: one line, and not too long.
std::string tidy(std::string text)
{
    constexpr std::size_t LONGEST = 120; // Bytes
    std::erase_if(text, [](char c) { return static_cast<unsigned char>(c) < 0x20 || c == 0x7F; });
    if (text.size() > LONGEST)
    {
        std::size_t end = LONGEST; // Not in the middle of a letter
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
        text.resize(end);
    }
    return text;
}

} // namespace

RegionInfo RegionInfo::of(const RegionFile& region)
{
    try
    {
        const json data = json::parse(region.readText({ "INFO" }, MOST_INFO));
        RegionInfo info;
        info.id      = tidy(data.at("id").get<std::string>());
        info.title   = tidy(data.at("title").get<std::string>());
        info.author  = tidy(data.value("author", ""));
        info.made    = tidy(data.value("made", ""));
        info.outline = data.at("outline").get<std::array<double, 4>>();
        info.credits = data.value("credits", std::vector<std::string>{});
        const json& land = data.at("land");
        info.name = tidy(land.at("name").get<std::string>());
        const auto along = [&](const char* way) { return land.at("tileBoundsLowerRight").at(way).get<int>() - land.at("tileBoundsUpperLeft").at(way).get<int>() + 1; };
        info.rows = along("row"), info.cols = along("col");

        const auto& [north, west, south, east] = info.outline;
        if (info.id.empty() || info.name.empty() || info.title.empty()) throw std::runtime_error("it has no name");
        if (!(north <= 90.0 && south >= -90.0 && north > south && west >= -180.0 && east <= 180.0 && east > west)) throw std::runtime_error("it is nowhere on the globe");
        return info;
    }
    catch (const json::exception& error) { throw std::runtime_error(region.path().string() + ": " + error.what()); }
    catch (const std::runtime_error& error) { throw std::runtime_error(region.path().string() + ": " + error.what()); }
}

RegionPicture RegionPicture::of(const RegionFile& region)
{
    constexpr std::size_t HEAD = 4; // Bytes: width and height
    try
    {
        const auto bytes = region.read({ "PICT" }, HEAD + 3 * 1024 * 1024);
        if (!bytes || bytes->size() < HEAD) return {};
        std::uint16_t size[2];
        std::memcpy(size, bytes->data(), HEAD);
        if (size[0] == 0 || size[1] == 0 || bytes->size() != HEAD + std::size_t{ 3 } * size[0] * size[1]) return {};
        return { size[0], size[1], { bytes->begin() + HEAD, bytes->end() } };
    }
    catch (const std::runtime_error& error) { std::cerr << error.what() << std::endl; }
    return {};
}

// -------------------------------------------------------------------------
// The level
// -------------------------------------------------------------------------

std::string safeLevel(const std::string& level)
{
    enum class What { Numbers, Name, NameAndCount, File };
    struct Word
    {
        std::string_view word;
        What             what;
        std::size_t      count = 1;
    };
    static constexpr Word KNOWN[] = {
        { "Camera", What::Numbers, 3 }, { "Player", What::Numbers, 6 }, { "Facing", What::Numbers }, { "PlantSeed", What::Numbers },
        { "DateTimePlace", What::Numbers, 4 }, { "CloudCover", What::Numbers }, { "Walker", What::Numbers, 3 }, { "Buggy", What::Numbers, 3 },
        { "Watercraft", What::Numbers, 3 }, { "Biplane", What::Numbers, 3 }, { "Character", What::Name }, { "Weather", What::Name },
        { "Animals", What::NameAndCount, 2 }, { "Plants", What::File }, { "Props", What::File }, { "Fences", What::File }, { "Bridges", What::File } };
    constexpr double MOST = 1e6;
    constexpr int    MOST_ANIMALS = 300, MOST_LINES = 100; // In all

    const auto number = [](std::string_view text) -> std::optional<double>
    {
        // Not from_chars, which the newest macOS lacks for fractions
        if (text.empty() || text.size() > 20 || text.find_first_not_of("+-.0123456789") != std::string_view::npos) return std::nullopt;
        std::istringstream in{ std::string(text) };
        double value = 0.0;
        if (!(in >> value) || in.peek() != std::istringstream::traits_type::eof() || std::abs(value) > MOST) return std::nullopt;
        return value;
    };
    const auto isPlain = [](std::string_view text, std::string_view also)
    {
        return !text.empty() && text.size() <= 64 && std::ranges::all_of(text, [&](char c) { return std::isalnum(static_cast<unsigned char>(c)) || also.contains(c) || static_cast<unsigned char>(c) >= 0x80; });
    };

    std::istringstream lines(level);
    std::string safe;
    int animals = 0, kept = 0;
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream parts(line);
        std::vector<std::string> words;
        for (std::string word; parts >> word;) words.push_back(word);
        if (words.empty()) continue;

        const auto known = std::ranges::find(KNOWN, words[0], &Word::word);
        bool isGood = known != std::end(KNOWN) && words.size() == known->count + 1 && kept < MOST_LINES;
        if (isGood) switch (known->what)
        {
            case What::Numbers: isGood = std::all_of(words.begin() + 1, words.end(), [&](const std::string& word) { return number(word).has_value(); }); break;
            case What::Name:    isGood = isPlain(words[1], "_-"); break;
            case What::NameAndCount:
            {
                const auto count = number(words[2]);
                isGood = isPlain(words[1], "_-") && count && *count >= 0.0 && animals + *count <= MOST_ANIMALS;
                if (isGood) animals += static_cast<int>(*count);
                break;
            }
            case What::File:
            {
                std::string_view name = words[1];
                if (name.starts_with("./")) name.remove_prefix(2);
                isGood = name.ends_with(".json") && isPlain(name.substr(0, name.size() - 5), "_-");
                break;
            }
        }
        if (!isGood)
        {
            if (words[0] != "Terrain") std::cerr << "Left out of the level of a region: " << tidy(line) << std::endl;
            continue;
        }
        ++kept;
        for (std::size_t i = 0; i < words.size(); ++i) safe += (i > 0 ? " " : "") + words[i];
        safe += '\n';
    }
    return safe;
}

std::optional<std::string> levelOf(const RegionFile& region)
{
    const auto bytes = region.read({ "LEVL" }, MOST_LEVEL);
    if (!bytes) return std::nullopt;
    return safeLevel({ bytes->begin(), bytes->end() });
}
