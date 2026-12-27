#include "environment/PropPlacements.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

PropPlacement parsePlacement(const nlohmann::json& entry)
{
    for (const auto& [key, value] : entry.items())
    {
        if (key != "x" && key != "z" && key != "yaw" && key != "scale")
            throw std::runtime_error("unknown setting \"" + key + "\"");
    }

    PropPlacement placement;
    placement.position = { entry.at("x").get<float>(), entry.at("z").get<float>() };
    placement.yaw      = entry.value("yaw", placement.yaw);
    placement.scale    = entry.value("scale", placement.scale);
    if (placement.scale <= 0.0f) throw std::runtime_error("scale must be above 0");
    return placement;
}

} // namespace

PropPlacements loadPropPlacements(const std::string& path)
{
    PropPlacements placements;

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open prop file: " << path << std::endl;
        return placements;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Prop file parse error (" << path << "): " << e.what() << std::endl;
        return placements;
    }
    if (!j.is_object())
    {
        std::cerr << "Prop file " << path << " must hold a list of placements per model name" << std::endl;
        return placements;
    }

    for (const auto& [model, entries] : j.items())
    {
        if (!entries.is_array())
        {
            std::cerr << path << ": " << model << " must be a list of placements" << std::endl;
            continue;
        }

        auto& list = placements[model];
        for (std::size_t i = 0; i < entries.size(); ++i)
        {
            try { list.push_back(parsePlacement(entries[i])); }
            catch (const std::exception& e)
            {
                std::cerr << path << ": skipped " << model << " number " << i + 1 << ": " << e.what() << std::endl;
            }
        }
    }
    return placements;
}
