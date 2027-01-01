/**
 * @file MadeLandmarks.h
 * @brief Stands the landmarks that the player's agent has made where they belong in the world.
 */

#pragma once

#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"

#include <map>
#include <string>
#include <vector>

class PlacedProps;
class RegionFile;

class MadeLandmarks
{
public:
    /** @param props Must outlive it. */
    MadeLandmarks(PlacedProps& props, const RegionFile& region, LandmarkShelf shelf = LandmarkShelf());

    /** @brief Takes in what has been made, changed or put away since the last time. */
    void refresh();

private:
    PlacedProps&          m_props;
    LandmarkShelf         m_shelf;
    std::vector<Landmark> m_landmarks;
    std::map<std::string, std::string> m_standing; ///< Ids, and the names of their models.
};
