#include "environment/Plants.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <set>
#include <stdexcept>

namespace {

void readRange(const nlohmann::json& entry, const char* key, PlantRange& range)
{
    if (!entry.contains(key)) return;
    const auto& pair = entry.at(key);
    if (!pair.is_array() || pair.size() != 2) throw std::runtime_error(std::string(key) + " must be [least, most]");
    range = { pair[0].get<float>(), pair[1].get<float>() };
    if (!(range.least <= range.most)) throw std::runtime_error(std::string(key) + " must have the smaller number first");
}

PlantGrowthRules readGrowth(const nlohmann::json& entry)
{
    static const std::set<std::string> KNOWN{ "size", "perHectare", "height", "slope", "woods", "scale", "patches", "nearWater", "inHollows", "with", "room" };
    for (const auto& [key, value] : entry.items())
        if (!KNOWN.contains(key)) throw std::runtime_error("unknown setting \"" + key + "\" in grows");

    PlantGrowthRules rules;
    const std::string size = entry.at("size").get<std::string>();
    if (size != "tree" && size != "plant" && size != "rock") throw std::runtime_error("size must be \"tree\", \"plant\" or \"rock\"");
    rules.size       = size == "tree" ? PlantSize::Tree : size == "rock" ? PlantSize::Rock : PlantSize::Plant;
    rules.perHectare = entry.at("perHectare").get<float>();
    rules.patches    = entry.value("patches", rules.patches);
    rules.nearWater  = entry.value("nearWater", rules.nearWater);
    rules.with       = entry.value("with", rules.with);
    rules.room       = entry.value("room", rules.room);
    rules.inHollows  = entry.value("inHollows", rules.inHollows);
    readRange(entry, "height", rules.height);
    readRange(entry, "slope", rules.slope);
    readRange(entry, "woods", rules.woods);
    readRange(entry, "scale", rules.scale);
    if (!(rules.perHectare >= 0.0f)) throw std::runtime_error("perHectare must not be below 0");
    if (!(rules.room >= 0.0f && rules.room <= 12.0f)) throw std::runtime_error("room must be from 0 to 12");
    if (!(rules.scale.least > 0.0f)) throw std::runtime_error("scale must be above 0");
    return rules;
}

} // namespace

PlantKinds loadPlantKinds(const std::string& path)
{
    PlantKinds kinds;
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open plant file: " << path << std::endl;
        return kinds;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Plant file parse error (" << path << "): " << e.what() << std::endl;
        return kinds;
    }
    if (!j.is_object())
    {
        std::cerr << "Plant file " << path << " must hold one entry per model name" << std::endl;
        return kinds;
    }

    for (const auto& [model, entry] : j.items())
    {
        try
        {
            for (const auto& [key, value] : entry.items())
                if (key != "bends" && key != "grows") throw std::runtime_error("unknown setting \"" + key + "\"");
            PlantKind kind;
            kind.bends = entry.value("bends", kind.bends);
            if (!(kind.bends >= 0.0f)) throw std::runtime_error("bends must not be below 0");
            if (entry.contains("grows")) kind.growth = readGrowth(entry.at("grows"));
            kinds[model] = kind;
        }
        catch (const std::exception& e)
        {
            std::cerr << path << ": skipped " << model << ": " << e.what() << std::endl;
        }
    }
    for (auto& [model, kind] : kinds)
    {
        if (!kind.growth || kind.growth->with.empty() || kinds.contains(kind.growth->with)) continue;
        std::cerr << path << ": " << model << " grows with " << kind.growth->with << ", which is not in the file" << std::endl;
        kind.growth->with.clear();
    }
    return kinds;
}

void Gusts::update(float dt, glm::vec2 windDirection, float windSpeed)
{
    // Gusts keep going a little in a calm, and plants tremble faster in a gale
    constexpr float SLOWEST = 0.6f, CALM = 0.5f, FASTER = 0.09f; // Metres per second, radians per second, and more of them for each metre per second
    m_offset += glm::dvec2(windDirection * std::max(windSpeed, SLOWEST) * dt);
    m_offset -= glm::floor(m_offset / REPEAT) * REPEAT;
    m_flutter = std::fmod(m_flutter + (CALM + FASTER * windSpeed) * dt, glm::two_pi<float>());
}
