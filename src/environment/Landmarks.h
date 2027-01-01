/**
 * @file Landmarks.h
 * @brief The landmarks that a region lists: what they are called, where they are, and their outline. Not how they look.
 */

#pragma once

#include <glm/glm.hpp>

#include <map>
#include <string>
#include <vector>

class RegionFile;

/** @brief Whether this is an id of OpenStreetMap, such as way/39248805. */
bool isLandmarkId(const std::string& id);

/// Something well known in a region.
struct Landmark
{
    enum class Kind { Building, Bridge, Lighthouse, Monument, Castle, Tower, Artwork, Other };

    std::string id;       ///< In OpenStreetMap, such as way/39248805. Stays the same when the region is made again.
    std::string name;
    std::string english;  ///< Its English name, if that is another one. May be empty.
    std::string wikidata; ///< Such as Q4867384. May be empty.
    Kind        kind = Kind::Other;
    glm::vec2   at{ 0.0f };      ///< X and Z of its middle in the world, in metres.
    float       turned = 0.0f;   ///< Degrees counterclockwise, as the yaw of a prop: 0 if it lies along the compass.
    std::vector<glm::vec2> shape; ///< In metres from its middle, before it is turned: x to the east, y to the north. Empty if only its place is known.
    bool        isClosed = false; ///< Whether the shape goes around it, or along it, as for some bridges.

    std::map<std::string, std::string> tags; ///< What else OpenStreetMap says, in its words, such as height. Only a few, and short.

    /** @brief A point of its shape in the world, as X and Z. */
    glm::vec2 inWorld(glm::vec2 point) const;
};

/**
 * @brief Those that a region lists, the most important first. None if it lists none, or the list can't be read.
 *
 * The file may come from anyone: whatever makes no sense or lies outside the region is left out.
 */
std::vector<Landmark> landmarksOf(const RegionFile& region);

/**
 * @brief Which landmarks have a model in the game: ids, and the names of their models. Comes from landmarks.json.
 *
 * Entries that can't be used are reported and skipped.
 */
std::map<std::string, std::string> loadLandmarkModels(const std::string& path);
