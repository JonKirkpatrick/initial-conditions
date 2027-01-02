#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace {

constexpr const char *MODEL = "model.glb", *SHARED = "asset.json";

std::string folderName(std::string id) ///< Ids have been checked: a word, a slash and digits
{
    if (const auto slash = id.find('/'); slash != std::string::npos) id[slash] = '-';
    return id;
}

} // namespace

fs::path LandmarkShelf::placeOf(const std::string& id) const { return m_folder / folderName(id); }
fs::path LandmarkShelf::beforeOf(const std::string& id) const { return m_folder / ("." + folderName(id) + ".before"); }

std::map<std::string, fs::path> LandmarkShelf::all() const
{
    std::map<std::string, fs::path> found;
    std::error_code error;
    for (fs::directory_iterator entry(m_folder, error), end; !error && entry != end; entry.increment(error))
    {
        std::string id = entry->path().filename().string();
        if (const auto dash = id.find('-'); dash != std::string::npos) id[dash] = '/';
        std::error_code none;
        if (isLandmarkId(id) && fs::is_regular_file(entry->path() / MODEL, none)) found.emplace(id, entry->path());
    }
    return found;
}

bool LandmarkShelf::hasBefore(const std::string& id) const
{
    std::error_code error;
    return isLandmarkId(id) && fs::is_regular_file(beforeOf(id) / MODEL, error);
}

int LandmarkShelf::sharedVersion(const std::string& id) const
{
    if (!isLandmarkId(id)) return 0;
    std::ifstream file(placeOf(id) / SHARED);
    if (!file) return 0;
    const nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
    return data.is_object() && data.contains("version") && data["version"].is_number_integer() ? std::max(data["version"].get<int>(), 1) : 1;
}

void LandmarkShelf::clear(const std::string& id) const
{
    const fs::path place = placeOf(id), before = beforeOf(id);
    if (!fs::exists(place)) return;
    if (sharedVersion(id) > 0 && fs::exists(before / MODEL) && !fs::exists(before / SHARED)) fs::remove_all(place); // The player's own stays
    else
    {
        fs::remove_all(before);
        fs::rename(place, before);
    }
}

bool LandmarkShelf::take(const std::string& id, const fs::path& folder)
{
    if (!isLandmarkId(id)) return false;
    const fs::path fresh = m_folder / ("." + folderName(id) + ".new");
    try
    {
        fs::remove_all(fresh); // From a game that came to a sudden end
        fs::create_directories(m_folder);
        fs::copy(folder, fresh, fs::copy_options::recursive);
        clear(id);
        fs::rename(fresh, placeOf(id));
    }
    catch (const fs::filesystem_error& error)
    {
        std::cerr << error.what() << std::endl;
        return false;
    }
    return true;
}

bool LandmarkShelf::putAway(const std::string& id)
{
    if (!isLandmarkId(id)) return false;
    try
    {
        if (!fs::exists(placeOf(id))) return false;
        clear(id);
    }
    catch (const fs::filesystem_error& error)
    {
        std::cerr << error.what() << std::endl;
        return false;
    }
    return true;
}

bool LandmarkShelf::bringBack(const std::string& id)
{
    if (!hasBefore(id)) return false;
    const fs::path place = placeOf(id), before = beforeOf(id), between = m_folder / ("." + folderName(id) + ".between");
    try
    {
        fs::remove_all(between);
        if (fs::exists(place)) fs::rename(place, between);
        fs::rename(before, place);
        if (fs::exists(between)) fs::rename(between, before);
    }
    catch (const fs::filesystem_error& error)
    {
        std::cerr << error.what() << std::endl;
        return false;
    }
    return true;
}
