/**
 * @file Ribbons.h
 * @brief Builds the ribbons of the map's roads once their land has loaded, makes them solid, and draws them.
 */

#pragma once

#include "environment/RoadRibbon.h"
#include "renderer/Model.h"

#include <glm/glm.hpp>
#include <memory>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief All of them, a chunk at a time. Must be destroyed while the window's OpenGL context is active.
 */
class Ribbons
{
public:
    static constexpr float SEEN = 5000.0f; ///< Metres from the camera.

    Ribbons(Land& land, CollisionWorld& collision, std::vector<RibbonLine> lines);

    Ribbons(const Ribbons&) = delete;
    Ribbons& operator=(const Ribbons&) = delete;

    /** @brief Builds chunks whose terrain has loaded: at first all at once, later one in every frame. */
    void placeWaiting();

    /**
     * @brief Draws those in view with the current program, which must be one of the mesh programs.
     * @param viewProj From positions relative to the camera.
     * @param range Metres from the camera.
     */
    void draw(const glm::mat4& viewProj, const glm::vec3& camera, float range = SEEN) const;

private:
    struct Built
    {
        std::unique_ptr<Model>      model;
        std::unique_ptr<ModelBatch> batch;
        glm::vec3                   lowest, highest; ///< Corners of a box around it.
    };

    Land&                   m_land;
    CollisionWorld&         m_collision;
    std::vector<glm::ivec2> m_waiting;
    std::vector<Built>      m_built;
    std::uint32_t           m_materials[RoadRibbons::SURFACES]{};
};
