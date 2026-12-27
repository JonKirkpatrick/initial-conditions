/**
 * @file OrbMovement.h
 * @brief Reads the file that says how each kind of orb gets around.
 */

#pragma once
#include <map>
#include <string>

/// How something flies, if at all.
enum class OrbFlight {
    None,
    Glide, ///< Always moves forward, and banks to turn.
    Hover  ///< Moves in any direction, or not at all.
};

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

    // Flyers use these instead of the first four
    OrbFlight flight = OrbFlight::None;
    float speed  = 6.0f;  ///< Usual speed, in metres per second.
    float height = 8.0f;  ///< Usual height above the ground, in metres for every size.
    float bank   = 30.0f; ///< Furthest it leans, in degrees. For gliders this limits how tightly they turn.
    float swoop  = 0.0f;  ///< How far gliders dive on the way, in metres.
};

/// Movement by species or character name.
using OrbMovements = std::map<std::string, OrbMovement>;

/// Loads orb movement from a JSON file. Entries that cannot be used are reported and skipped.
OrbMovements loadOrbMovements(const std::string& path);
