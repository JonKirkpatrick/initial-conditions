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
    if (!fs::exists(m_landfall / "landfall" / "regionfile.py", error)) return "The Landfall at " + m_landfall.string() + " is too old for this game. Update it there with git pull.";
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

    const fs::path folder = m_locations.building(), recipe = folder / "recipe.toml", cache = m_locations.folder() / "cache";
    try
    {
        fs::remove_all(folder); // From a game that came to a sudden end
        fs::create_directories(folder);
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
                           "landfall", "build", recipe.string(), "--cache", cache.string(), "--out", folder.string() }))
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
    if (m_settling.valid())
    {
        m_isStopped = true;
        try { m_settling.get(); }
        catch (const std::exception&) {} // That it was stopped
    }
    tidyUp();
    m_progress.clear();
    m_trouble = "Stopped. What was downloaded is kept.";
}

void LocationBuilder::update()
{
    if (!isBusy()) return;
    if (m_settling.valid())
    {
        if (m_settling.wait_for(std::chrono::seconds(0)) == std::future_status::ready) finish();
        return;
    }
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
    if (!isBusy()) settle();
}

void LocationBuilder::settle()
{
    m_progress.clear();
    if (!m_isWritten)
    {
        m_trouble = m_lines.empty() ? "Landfall stopped without a word." : m_lines.back();
        tidyUp();
        return;
    }
    m_lines.push_back("Looking for a place to start");
    m_isStopped = false;
    m_settling  = std::async(std::launch::async, [this, name = m_region.name, made = m_locations.building() / Locations::fileName(m_region), out = m_locations.folder() / Locations::fileName(m_region)]
    {
        const auto start = findStart(TerrainManifest::loadFromFile(made), m_isStopped);
        if (!start) throw std::runtime_error("There is no land here to stand on. Try a region with more of it.");
        const std::string level = levelFor(levelPattern(), name, *start);
        RegionFile::replace(made, { { { "LEVL" }, { level.begin(), level.end() } } });
        if (fs::exists(out)) throw std::runtime_error("There is already a file " + out.string());
        fs::rename(made, out);
    });
}

void LocationBuilder::finish()
{
    m_progress.clear();
    try
    {
        m_settling.get();
        m_locations.load();
        m_finished = m_region.name;
    }
    catch (const std::exception& error) { m_trouble = error.what(); }
    tidyUp();
}

void LocationBuilder::tidyUp()
{
    std::error_code error;
    fs::remove_all(m_locations.building(), error);
}

std::string LocationBuilder::took() const
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_began).count();
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}
