/**
 * @file PlantGrowth.h
 * @brief Decides which plants grow where, from the shape of the land.
 */

#pragma once
#include "environment/Cover.h"
#include "environment/Plants.h"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

/// What plants need to know about the land.
struct PlantGround {
    std::function<float(float x, float z)> height; ///< Metres.
    float seaLevel = 0.0f;
    std::function<float(float x, float z)> toRoad; ///< Metres to the edge of the nearest road, negative on it. None if empty.
    std::function<float(float x, float z)> water;  ///< Height of the water at a place, for lakes and rivers. Only the sea if empty.
    std::function<const CoverKind&(float x, float z)> cover; ///< What covers it. All of it is unknown if empty.

    float waterAt(float x, float z) const { return water ? water(x, z) : seaLevel; }
};

/// A place that plants leave free.
struct KeepClear {
    glm::vec2 centre;        ///< World X and Z.
    float     ofTrees  = 0.0f; ///< Metres around it without trunks.
    float     ofPlants = 0.0f; ///< Metres around it without anything smaller.
};

/// One plant that grew by itself, or a rock that the ice left behind.
struct WildPlant {
    std::size_t kind; ///< In the list given to PlantGrowth.
    glm::vec3   position;
    float       yaw;     ///< Radians.
    float       scale;
    float       variety; ///< From 0 to 1, different for each.
};

/**
 * @brief Grows plants cell by cell.
 *
 * The same seed and land always give the same plants, in whatever order the cells are asked for.
 * Nothing is stored here, so several threads may use it at once.
 */
class PlantGrowth {
public:
    /**
     * @param kinds Those that do not grow by themselves are never picked.
     * @param patchesOf For each kind, the one whose patches it shares: usually itself. Empty if all do.
     */
    PlantGrowth(std::vector<PlantKind> kinds, std::uint32_t seed, std::vector<std::size_t> patchesOf = {});

    static constexpr float TREE_CELL  = 128.0f; ///< Metres along the side of a cell of trees.
    static constexpr float PLANT_CELL = 32.0f;  ///< And of a cell of smaller plants.
    static constexpr float cellSize(PlantSize size) { return size == PlantSize::Plant ? PLANT_CELL : TREE_CELL; } ///< Rocks share the cells of trees.

    /// How far beyond its edges a cell looks at the land.
    static constexpr float LOOKS_AROUND = 32.0f;

    /// Everything of one size that grows in the cell from `cell * cellSize` to `(cell + 1) * cellSize`.
    std::vector<WildPlant> grow(PlantSize size, glm::ivec2 cell, const PlantGround& ground,
                                const std::vector<KeepClear>& keepClear) const;

    /// How wooded the land would be at a place if nothing were known of it, from 0 in the open to 1 deep in the woods.
    float woodsAt(glm::vec2 xz) const;

    /// What covers a place. Its edges waver by some metres, since they are mapped with straight lines.
    CoverKind coverAt(glm::vec2 xz, const PlantGround& ground) const;

private:
    /// Everything that grows at a range of spots. The last ones are included.
    std::vector<WildPlant> growAt(PlantSize size, glm::ivec2 from, glm::ivec2 to, const PlantGround& ground,
                                  const std::vector<KeepClear>& keepClear) const;

    /// Smooth hills and hollows between 0 and 1, about `metres` across.
    float patches(glm::vec2 xz, float metres, std::uint32_t which) const;

    std::vector<PlantKind> m_kinds;
    std::vector<std::size_t> m_patchesOf;
    std::uint32_t          m_seed;
};
