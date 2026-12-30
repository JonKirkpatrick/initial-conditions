/**
 * @file RoadBridges.h
 * @brief Builds the bridges of the map's roads once their land has loaded, makes them solid, and draws them.
 */

#pragma once

#include "environment/RoadBridge.h"
#include "renderer/Model.h"

#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief All of them. Must be destroyed while the window's OpenGL context is active.
 */
class RoadBridges
{
public:
    static constexpr float SEEN = 3000.0f; ///< Metres from the camera.

    RoadBridges(Land& land, CollisionWorld& collision, std::vector<RoadBridgeLine> lines);

    RoadBridges(const RoadBridges&) = delete;
    RoadBridges& operator=(const RoadBridges&) = delete;

    /** @brief Builds those whose terrain has loaded: at first all at once, later a few in every frame. */
    void placeWaiting();

    /**
     * @brief Draws those in view with the current program, which must be one of the mesh programs.
     * @param viewProj From positions relative to the camera.
     * @param range Metres from the camera.
     */
    void draw(const glm::mat4& viewProj, const glm::vec3& camera, float range = SEEN) const;

    /** @brief How many stand. */
    std::size_t built() const { return m_built.size(); }

    /** @brief Whether one may still be built at a place, so nothing should grow there yet. */
    bool isWaitingAt(float x, float z) const;

private:
    struct Built
    {
        std::unique_ptr<Model>      model;
        std::unique_ptr<ModelBatch> batch;
        glm::vec3                   lowest, highest; ///< Corners of a box around it.
    };

    void build(std::size_t index);

    Land&                       m_land;
    CollisionWorld&             m_collision;
    std::vector<RoadBridgeLine> m_lines;
    std::vector<std::size_t>    m_waiting; ///< In m_lines.
    std::vector<glm::vec4>      m_reach;   ///< For each of m_lines: least X and Z, and most, that it and its ramps may cover.
    std::vector<Built>          m_built;
    std::array<std::uint32_t, RoadBridge::SURFACES> m_materials{};
};
