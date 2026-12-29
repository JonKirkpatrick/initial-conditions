/**
 * @file Plants.h
 * @brief How plants behave, and the gusts of wind that bend them.
 */

#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>

/// What one kind of plant is like.
struct PlantKind {
    float bends = 0.0f; ///< Radians per metre of its height, for every metre per second of wind. 0 stands still.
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
