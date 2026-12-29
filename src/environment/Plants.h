/**
 * @file Plants.h
 * @brief How plants behave, and the gusts of wind that bend them.
 */

#pragma once
#include <glm/glm.hpp>
#include <map>
#include <optional>
#include <string>

/// From the least to the most of something.
struct PlantRange {
    float least = 0.0f;
    float most  = 0.0f;
};

/// Trees and rocks are seen from far away, and everything else only near the camera. Plants grow around the rocks.
enum class PlantSize { Tree, Plant, Rock };

/// Where a kind of plant grows by itself.
struct PlantGrowthRules {
    PlantSize  size       = PlantSize::Plant;
    float      perHectare = 0.0f;             ///< How many, where everything suits it.
    PlantRange height     { 0.5f, 1000.0f };  ///< Metres above the sea.
    PlantRange slope      { 0.0f, 25.0f };    ///< Degrees.
    PlantRange woods      { 0.0f, 1.0f };     ///< 0 is open land and 1 is deep in the woods.
    PlantRange scale      { 0.8f, 1.1f };
    float      patches    = 0.0f;             ///< Metres across the patches it grows in, or 0 to be spread evenly.
    std::string with;                         ///< Another kind that it shares its patches with, or empty.
    float      room       = 0.0f;             ///< Metres to the next tree that wants room, at most 12, or 0 to stand anywhere.
    float      nearWater  = 0.0f;             ///< Metres it grows at most from the sea, or 0 for anywhere.
    bool       inHollows  = false;            ///< Only where the land around is higher.
};

/// What one kind of plant is like.
struct PlantKind {
    float bends = 0.0f; ///< Radians per metre of its height, for every metre per second of wind. 0 stands still.
    float radius = 0.0f; ///< Metres from the middle to the side of its model, for rocks. Whoever knows the models sets it.
    std::optional<PlantGrowthRules> growth; ///< Empty for those that never grow by themselves.
};

/// By the model name given in assets.txt.
using PlantKinds = std::map<std::string, PlantKind>;

/**
 * @brief Loads the kinds of plants from a JSON file.
 *
 * Entries that cannot be used are reported and skipped; the rest still load.
 */
PlantKinds loadPlantKinds(const std::string& path);

/**
 * @brief Gusts that travel over the land with the wind.
 *
 * They only ever move on, so that a change of the wind never makes them jump. The shaders do the bending.
 */
class Gusts {
public:
    static constexpr double REPEAT = 512.0; ///< Metres. As in common/meshInstance.glsl.

    void update(float dt, glm::vec2 windDirection, float windSpeed);

    glm::vec2 offset()  const { return glm::vec2(m_offset); } ///< Metres, from 0 to REPEAT.
    float     flutter() const { return m_flutter; }           ///< Radians, from 0 to a full turn.

private:
    glm::dvec2 m_offset{ 0.0 };
    float      m_flutter = 0.0f;
};
