/**
 * @file Cover.h
 * @brief What covers the land, as its tiles tell: woods, marshes, fields, towns. And what that means for plants and colours.
 */

#pragma once

#include "environment/Plants.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <string_view>

/// The numbers in the tiles. Must match landfall/cover.py.
enum class Cover : std::uint8_t { Unknown, Woods, Scrub, Heath, Marsh, Grass, Field, Rock, Sand, Town, Works, Park, Ice, Count };

/// What files call them, in the same order.
inline constexpr std::array<std::string_view, static_cast<std::size_t>(Cover::Count)> COVER_NAMES{
    "unknown", "woods", "scrub", "heath", "marsh", "grass", "field", "rock", "sand", "town", "works", "park", "ice"
};

/// What one kind of cover does to the land.
struct CoverKind
{
    PlantRange woods{ 0.0f, 1.0f }; ///< How wooded it is, from its most open places to its densest.
    float      trees  = 1.0f;       ///< Share of the trees that would grow there otherwise.
    float      plants = 1.0f;       ///< And of the smaller plants.
    float      rocks  = 1.0f;       ///< And of the boulders.
    bool       isWet  = false;      ///< Whether plants that like hollows grow anywhere in it.
    glm::vec3  tint{ 1.0f };        ///< The colour of grass is multiplied with it.
    float      bare   = 0.0f;       ///< Share of gravel instead of grass, from 0 to 1.
};

using CoverKinds = std::array<CoverKind, static_cast<std::size_t>(Cover::Count)>;

/// The kind for a number from a tile. Those that are not known yet count as unknown.
inline const CoverKind& coverKind(const CoverKinds& kinds, std::uint8_t number)
{
    return kinds[number < kinds.size() ? number : 0];
}

/**
 * @brief Loads what each kind of cover does from a JSON file.
 *
 * Entries that cannot be used are reported and skipped. Kinds that are not named leave the land as it is.
 */
CoverKinds loadCoverKinds(const std::string& path);
