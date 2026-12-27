/**
 * @file FencePlacements.h
 * @brief Reads the file that says where fences run, and splits them into pieces.
 */

#pragma once
#include "environment/PropPlacements.h"
#include <string>
#include <vector>

/**
 * @brief The models a kind of fence is built from.
 *
 * Every piece starts at its origin and runs along +X. A straight piece has a post at its start
 * only; the thicker posts of corners, ends and gate frames cover it.
 */
struct FenceStyle {
    std::vector<std::string> straight; ///< Versions to alternate between.
    std::string corner;
    std::string end;
    std::string gateFrame;
    std::string gate;                  ///< The part that swings, with its hinge at the origin.
    float straightLength = 2.0f;       ///< Metres between the posts.
    float gateLength     = 2.0f;       ///< Metres between the posts of the gate frame.
    float hinge          = 0.0f;       ///< Metres from the start of the gate frame to the hinge.
};

/// A gate in a fence.
struct FenceGate {
    sf::Vector2f position;    ///< World X and Z of its middle. The nearest place on the fence is used.
    float        open = 0.0f; ///< Degrees, swinging towards the back of the fence.
};

/// One fence. Its front is on the left when following the points.
struct FenceRun {
    std::vector<sf::Vector2f> points; ///< World X and Z where it starts, turns and ends.
    std::vector<FenceGate>    gates;
    bool closed = false;              ///< Also joins the last point to the first.
};

/**
 * @brief Works out the pieces of a fence.
 *
 * Straight pieces are stretched or squeezed a little to fit between the posts that have to be
 * somewhere. Throws std::runtime_error if a gate does not fit.
 */
PropPlacements buildFence(const FenceStyle& style, const FenceRun& run);

/**
 * @brief Loads every fence in a JSON file, as props.
 *
 * Styles and fences that cannot be used are reported and skipped; the rest still load.
 */
PropPlacements loadFences(const std::string& path);
