/**
 * @file PropsAreThere.cpp
 * @brief Every model in assets.txt loads, and everything in props.json stands in the world.
 */

#include "Harness.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>

const sf::Vector2u testWindow{640, 360};

int main()
{
    TestGame g;
    auto& assets = Assets::Instance();
    int models = 0;
    std::string line, missing;
    for (std::ifstream file("assets.txt"); std::getline(file, line);)
    {
        std::istringstream words(line);
        std::string type, name;
        words >> type >> name;
        if (type != "Model") continue;
        ++models;
        if (!assets.getModel(name)) missing += " " + name;
    }
    printf("%d models, %zu of %zu materials, missing:%s\n", models, assets.m_materials.size(), MaterialUBO::kMaxEntries, missing.c_str());
    ck("every model loads", models > 0 && missing.empty());
    ck("there is room for more materials", assets.m_materials.size() + 40 < MaterialUBO::kMaxEntries);

    std::set<const Model*> placed;
    for (const auto& group : g.camp->m_placedProps->m_propGroups)
        if (!group.placed.empty() || !group.waiting.empty()) placed.insert(group.model);
    std::string absent;
    const auto props = nlohmann::json::parse(std::ifstream("props.json"));
    for (const auto& [name, places] : props.items())
        if (!places.empty() && !placed.contains(assets.getModel(name))) absent += " " + name;
    printf("not in the world:%s\n", absent.c_str());
    ck("every prop stands in the world", absent.empty());
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
