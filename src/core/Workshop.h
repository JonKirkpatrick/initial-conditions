/**
 * @file Workshop.h
 * @brief Whether this copy of the game has the tools for making what is in it.
 */

#pragma once

#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

namespace Workshop {

/** @brief Only says yes if the file is there and says so: what players get comes without it, and with no tools. */
inline bool hasTools(const std::string& path = "workshop.json")
{
    std::ifstream file(path);
    const auto settings = nlohmann::json::parse(file, nullptr, false);
    return settings.is_object() && settings.value("tools", nlohmann::json(false)) == nlohmann::json(true);
}

} // namespace Workshop
