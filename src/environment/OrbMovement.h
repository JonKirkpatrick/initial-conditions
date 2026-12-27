/**
 * @file OrbMovement.h
 * @brief Reads the file that says how each kind of orb gets around.
 */

#pragma once
#include <map>
#include <string>

/**
 * @brief How one kind of orb gets around, for an orb of 1 m radius. Others are scaled to match.
 */
struct OrbMovement {
    float strength  = 5.0f;  ///< Speed it pushes off with, in metres per second.
    float angle     = 45.0f; ///< Degrees above the ground that it pushes off at.
    float rate      = 1.0f;  ///< Most bounces per second. It cannot push off again before it lands.
    float rollSlope = 8.0f;  ///< Degrees. It rolls down slopes steeper than this; 90 for never.
    float roam      = 40.0f; ///< Furthest it wanders at a time, in metres.
    float rest      = 40.0f; ///< Average seconds between wanders.
};

/// Movement by species or character name.
using OrbMovements = std::map<std::string, OrbMovement>;

/// Loads orb movement from a JSON file. Entries that cannot be used are reported and skipped.
OrbMovements loadOrbMovements(const std::string& path);
