#include "environment/OrbMovement.h"

#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {

OrbMovement parseMovement(const nlohmann::json& entry)
{
    if (!entry.is_object()) throw std::runtime_error("must be a group of settings");

    OrbMovement m;
    for (const auto& [key, value] : entry.items())
    {
        const auto read = [&](float& setting, float lowest, float highest)
        {
            setting = value.get<float>();
            if (setting < lowest || setting > highest)
                throw std::runtime_error(key + " must be from " + std::to_string(lowest) + " to " + std::to_string(highest));
        };

        if      (key == "strength")  read(m.strength, 0.5f, 25.0f);
        else if (key == "angle")     read(m.angle, 10.0f, 85.0f);
        else if (key == "rate")      read(m.rate, 0.05f, 10.0f);
        else if (key == "rollSlope") read(m.rollSlope, 0.0f, 90.0f);
        else if (key == "roam")      read(m.roam, 1.0f, 500.0f);
        else if (key == "rest")      read(m.rest, 0.0f, 3600.0f);
        else throw std::runtime_error("unknown setting \"" + key + "\"");
    }
    return m;
}

} // namespace

OrbMovements loadOrbMovements(const std::string& path)
{
    OrbMovements movements;

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open orb movement file: " << path << std::endl;
        return movements;
    }

    nlohmann::json j;
    try { file >> j; }
    catch (const nlohmann::json::parse_error& e)
    {
        std::cerr << "Orb movement parse error (" << path << "): " << e.what() << std::endl;
        return movements;
    }
    if (!j.is_object())
    {
        std::cerr << "Orb movement file " << path << " must hold settings per species name" << std::endl;
        return movements;
    }

    for (const auto& [name, entry] : j.items())
    {
        try { movements[name] = parseMovement(entry); }
        catch (const std::exception& e)
        {
            movements.erase(name);
            std::cerr << path << ": skipped " << name << ": " << e.what() << std::endl;
        }
    }
    return movements;
}
