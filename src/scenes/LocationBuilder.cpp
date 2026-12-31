#include "scenes/LocationBuilder.h"

#include <cstdlib>
#include <format>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

bool isInPath(const std::string& program)
{
    const char* path = std::getenv("PATH");
    std::istringstream folders(path != nullptr ? path : "");
    for (std::string folder; std::getline(folders, folder, ':');)
        if (!folder.empty() && access((folder + "/" + program).c_str(), X_OK) == 0) return true;
    return false;
}

} // namespace

LocationBuilder::LocationBuilder(Locations& locations, const std::string& settings)
    : m_locations(locations)
{
    std::ifstream file(settings);
    const nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
    std::string folder = "../../landfall";
    if (json.is_object() && json.contains("folder") && json["folder"].is_string()) folder = json["folder"];
    else std::cerr << settings << " does not say in which folder Landfall is" << std::endl;
    m_landfall = fs::absolute(folder).lexically_normal();
}

std::string LocationBuilder::missing() const
{
    std::error_code error;
    if (!fs::exists(worldMap(), error))
        return "Landfall makes the land, and it is not at " + m_landfall.string() + ". Get it from github.com/JonKirkpatrick/landfall, or say in landfall.json where it is.";
    if (!isInPath("uv")) return "Landfall needs uv to run. Get it from docs.astral.sh/uv, and then start the game again.";
    return {};
}

bool LocationBuilder::start(const Region& region)
{
    if (isBusy()) return false;
    m_region = region;
    m_lines.clear();
    m_progress.clear();
    m_finished.clear();
    m_isWritten = false;
    m_trouble   = missing();
    if (m_trouble.empty()) m_trouble = region.problem();
    if (m_trouble.empty() && m_locations.isTaken(region.name)) m_trouble = "There is already a location called " + region.title + ".";
    if (!m_trouble.empty()) return false;

    const fs::path recipe = m_locations.recipePath(region), folder = m_locations.folder();
    try
    {
        fs::create_directories(recipe.parent_path());
        std::ofstream file(recipe);
        file << region.recipe();
        if (!file.flush()) throw std::runtime_error("Could not write " + recipe.string());
    }
    catch (const std::exception& error)
    {
        m_trouble = error.what();
        return false;
    }

    // The shell only joins what goes wrong to the rest of what it says. The words after its name stay words
    if (!m_program.start({ "sh", "-c", "exec \"$@\" 2>&1", "sh", "env", "PYTHONUNBUFFERED=1", "uv", "run", "--quiet", "--project", m_landfall.string(),
                           "landfall", "build", recipe.string(), "--cache", (folder / "cache").string(), "--out", (folder / "tiles").string() }))
    {
        m_trouble = "Landfall could not be started.";
        return false;
    }
    m_began = std::chrono::steady_clock::now();
    return true;
}

void LocationBuilder::stop()
{
    if (!isBusy()) return;
    m_program.stop();
    m_progress.clear();
    m_trouble = "Stopped. What was downloaded is kept.";
}

void LocationBuilder::update()
{
    if (!isBusy()) return;
    for (const std::string& line : m_program.read())
    {
        // Landfall sets how far a download is a little to the right
        if (line.starts_with("  ")) m_progress = line.substr(2);
        else if (!line.empty())
        {
            m_progress.clear();
            m_lines.push_back(line);
            m_isWritten |= line.starts_with("Written to ");
        }
    }
    if (!isBusy()) finish();
}

void LocationBuilder::finish()
{
    m_progress.clear();
    if (!m_isWritten)
    {
        m_trouble = m_lines.empty() ? "Landfall stopped without a word." : m_lines.back();
        return;
    }
    try
    {
        const fs::path terrain = m_locations.terrainPath(m_region);
        const auto start = findStart(terrain);
        if (!start)
        {
            m_trouble = "There is no land here to stand on. Try a region with more of it.";
            return;
        }
        std::ifstream file("new_location.txt");
        const std::string pattern{ std::istreambuf_iterator<char>(file), {} };
        if (pattern.empty()) throw std::runtime_error("new_location.txt is missing");
        m_locations.add(m_region, levelFor(pattern, terrain, m_region, *start));
        m_finished = m_region.name;
    }
    catch (const std::exception& error) { m_trouble = std::string("The land is there, but it could not be added: ") + error.what(); }
}

std::string LocationBuilder::took() const
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_began).count();
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}
