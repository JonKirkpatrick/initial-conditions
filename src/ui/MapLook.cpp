#include "ui/MapLook.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string_view>

namespace {

/// In the order of MapColours::Part.
constexpr std::array<std::string_view, MapColours::PARTS> PARTS{
    "water", "border", "path", "street", "main", "highway", "text", "label", "player", "home"
};

/// From "#rrggbb".
glm::vec4 readColour(const std::string& text)
{
    if (text.size() != 7 || text[0] != '#' || !std::all_of(text.begin() + 1, text.end(), [](unsigned char c) { return std::isxdigit(c); }))
        throw std::runtime_error("a colour must look like \"#a0b1c2\"");
    const unsigned long all = std::stoul(text.substr(1), nullptr, 16);
    return { static_cast<float>(all >> 16 & 255) / 255.0f, static_cast<float>(all >> 8 & 255) / 255.0f, static_cast<float>(all & 255) / 255.0f, 1.0f };
}

glm::vec2 readSize(const nlohmann::json& entry)
{
    constexpr float LEAST = 100.0f, MOST = 1000.0f;
    const auto size = entry.get<std::array<float, 2>>();
    if (!(std::min(size[0], size[1]) >= LEAST && std::max(size[0], size[1]) <= MOST)) throw std::runtime_error("must be [width, height], each from 100 to 1000");
    return { size[0], size[1] };
}

} // namespace

MapColours MapColours::between(const MapColours& a, const MapColours& b, float share)
{
    MapColours mixed;
    for (std::size_t i = 0; i < a.cover.size(); ++i) mixed.cover[i] = glm::mix(a.cover[i], b.cover[i], share);
    for (std::size_t i = 0; i < a.parts.size(); ++i) mixed.parts[i] = glm::mix(a.parts[i], b.parts[i], share);
    return mixed;
}

MapLook loadMapLook(const std::string& path)
{
    MapLook look;
    for (MapColours* colours : { &look.day, &look.night })
    {
        colours->cover.fill(glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
        colours->parts.fill(glm::vec4(0.5f, 0.5f, 0.5f, 1.0f));
    }
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open map file: " << path << std::endl;
        return look;
    }
    const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
    if (!j.is_object())
    {
        std::cerr << "Map file " << path << " must hold an object" << std::endl;
        return look;
    }

    const auto attempt = [&](const std::string& name, auto&& read)
    {
        try { read(); }
        catch (const std::exception& e) { std::cerr << path << ": skipped " << name << ": " << e.what() << std::endl; }
    };
    const auto readColours = [&](const std::string& when, const nlohmann::json& entries, MapColours& colours)
    {
        for (const auto& [name, entry] : entries.items())
            attempt(when + " " + name, [&]
            {
                const auto cover = std::ranges::find(COVER_NAMES, name);
                const auto part  = std::ranges::find(PARTS, name);
                if (cover == COVER_NAMES.end() && part == PARTS.end()) throw std::runtime_error("the map has no such thing");
                (cover != COVER_NAMES.end() ? colours.cover[cover - COVER_NAMES.begin()] : colours.parts[part - PARTS.begin()]) = readColour(entry.get<std::string>());
            });
    };
    for (const auto& [name, entry] : j.items())
        attempt(name, [&]
        {
            if (name == "small") look.small = readSize(entry);
            else if (name == "large") look.large = readSize(entry);
            else if (name == "day") readColours(name, entry, look.day);
            else if (name == "night") readColours(name, entry, look.night);
            else if (name == "metresPerPixel")
            {
                const float metres = entry.get<float>();
                if (!(metres >= 0.5f && metres <= 10.0f)) throw std::runtime_error("must be from 0.5 to 10");
                look.metresPerPixel = metres;
            }
            else throw std::runtime_error("unknown setting");
        });
    return look;
}
