#include "environment/Plants.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <stdexcept>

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
                if (key != "bends") throw std::runtime_error("unknown setting \"" + key + "\"");
            PlantKind kind;
            kind.bends = entry.value("bends", kind.bends);
            if (!(kind.bends >= 0.0f)) throw std::runtime_error("bends must not be below 0");
            kinds[model] = kind;
        }
        catch (const std::exception& e)
        {
            std::cerr << path << ": skipped " << model << ": " << e.what() << std::endl;
        }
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
