#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"

#include <iostream>

namespace fs = std::filesystem;

namespace {

constexpr const char* MODEL = "model.glb";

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

bool LandmarkShelf::putAway(const std::string& id)
{
    if (!isLandmarkId(id)) return false;
    try
    {
        fs::remove_all(beforeOf(id));
        fs::rename(placeOf(id), beforeOf(id));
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
