#include "environment/Cover.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string_view>

namespace {

/// In the order of Cover.
constexpr std::array<std::string_view, static_cast<std::size_t>(Cover::Count)> NAMES{
    "unknown", "woods", "scrub", "heath", "marsh", "grass", "field", "rock", "sand", "town", "works", "park", "ice"
};

CoverKind readKind(const nlohmann::json& entry)
{
    static const std::set<std::string> KNOWN{ "woods", "trees", "plants", "rocks", "wet", "tint", "bare" };
    for (const auto& [key, value] : entry.items())
        if (!KNOWN.contains(key)) throw std::runtime_error("unknown setting \"" + key + "\"");

    CoverKind kind;
    if (entry.contains("woods"))
    {
        const auto woods = entry.at("woods").get<std::array<float, 2>>();
        kind.woods = { woods[0], woods[1] };
        if (!(woods[0] >= 0.0f && woods[0] <= woods[1] && woods[1] <= 1.0f)) throw std::runtime_error("woods must be [least, most], from 0 to 1");
    }
    if (entry.contains("tint"))
    {
        const auto tint = entry.at("tint").get<std::array<float, 3>>();
        kind.tint = { tint[0], tint[1], tint[2] };
    }
    kind.trees  = entry.value("trees", kind.trees);
    kind.plants = entry.value("plants", kind.plants);
    kind.rocks  = entry.value("rocks", kind.rocks);
    kind.isWet  = entry.value("wet", kind.isWet);
    kind.bare   = entry.value("bare", kind.bare);
    if (!(std::min({ kind.trees, kind.plants, kind.rocks, kind.tint.r, kind.tint.g, kind.tint.b }) >= 0.0f)) throw std::runtime_error("nothing may be below 0");
    if (!(kind.bare >= 0.0f && kind.bare <= 1.0f)) throw std::runtime_error("bare must be from 0 to 1");
    return kind;
}

} // namespace

CoverKinds loadCoverKinds(const std::string& path)
{
    CoverKinds kinds;
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open cover file: " << path << std::endl;
        return kinds;
    }
    const nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
    if (!j.is_object())
    {
        std::cerr << "Cover file " << path << " must hold one entry per kind of cover" << std::endl;
        return kinds;
    }
    for (const auto& [name, entry] : j.items())
    {
        try
        {
            const auto known = std::ranges::find(NAMES, name);
            if (known == NAMES.end()) throw std::runtime_error("there is no such cover");
            kinds[known - NAMES.begin()] = readKind(entry);
        }
        catch (const std::exception& e)
        {
            std::cerr << path << ": skipped " << name << ": " << e.what() << std::endl;
        }
    }
    return kinds;
}
