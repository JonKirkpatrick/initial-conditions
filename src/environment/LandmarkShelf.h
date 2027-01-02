/**
 * @file LandmarkShelf.h
 * @brief The folder with the landmarks that the player's agent has made, or that others have shared.
 */

#pragma once

#include <filesystem>
#include <map>
#include <string>

/**
 * @brief Each landmark has a folder there that is named after its id, such as way-39248805, with model.glb in it.
 *
 * tools/landmarks/maker.py puts them there. Ids are those of OpenStreetMap, so a model fits every region that has its landmark, also
 * when the region is made again. One that is replaced or put away stays as .way-39248805.before, until the next one is.
 *
 * One from the catalogue has asset.json as well. It never pushes out the last one that the player's own agent has made, as it can be had again.
 */
class LandmarkShelf
{
public:
    explicit LandmarkShelf(std::filesystem::path folder = "landmarks") : m_folder(std::move(folder)) {}

    const std::filesystem::path& folder() const { return m_folder; }

    /** @brief The landmarks that are there: their ids and their folders. */
    std::map<std::string, std::filesystem::path> all() const;

    /** @brief Whether there is one from before that can come back. */
    bool hasBefore(const std::string& id) const;

    /** @brief The version of the one that is there, if it came from the catalogue. 0 if there is none, or the player's agent made it. */
    int sharedVersion(const std::string& id) const;

    /// @name Changes
    /// Each returns whether it worked.
    /// @{
    bool putAway(const std::string& id);   ///< It can still be brought back.
    bool bringBack(const std::string& id); ///< The one from before. If there is one now, they change places.
    bool take(const std::string& id, const std::filesystem::path& folder); ///< Copies one there. What was there can be brought back.
    /// @}

private:
    std::filesystem::path placeOf(const std::string& id) const;
    std::filesystem::path beforeOf(const std::string& id) const;
    void clear(const std::string& id) const; ///< Makes room for another. May throw.

    std::filesystem::path m_folder;
};
