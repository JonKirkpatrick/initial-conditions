/**
 * @file PlacedProps.h
 * @brief Everything the level puts somewhere on purpose: trees, boulders, fences and bridges.
 */

#pragma once

#include "environment/Bridge.h"
#include "environment/Plants.h"
#include "environment/PropPlacements.h"
#include "renderer/Model.h"

#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief Stands props on the land once it has loaded, makes them solid, and draws them.
 *
 * Must be destroyed while the window's OpenGL context is active.
 */
class PlacedProps
{
public:
    /** @brief Every copy of one kind of prop. */
    struct PropGroup
    {
        const Model*                model = nullptr;
        std::unique_ptr<ModelBatch> batch;
        std::vector<ModelInstance>  placed;  ///< Copies standing on the terrain.
        std::vector<PropPlacement>  waiting; ///< Copies whose terrain has not loaded yet, so their height is unknown.
        float                       bends = 0.0f; ///< See PlantKind.
        std::vector<std::uint32_t>  solid;   ///< Shapes of the placed copies in the collision world. Not of bridges, which stay.
    };

    /** @brief A gate that was just hung. */
    struct Hung
    {
        std::size_t group;     ///< In `groups()`.
        std::size_t index;     ///< In that group's placed copies.
        std::vector<std::uint32_t> shapes; ///< In the collision world, one per collider of its model.
        glm::vec3   hinge;     ///< World position.
        float       length;    ///< Metres from the hinge to the far end.
        float       closedYaw; ///< Degrees, as in PropPlacement.
        float       swing;     ///< Degrees it is open.
    };

    /** @param bridges Those to build once their land has loaded. */
    PlacedProps(Land& land, CollisionWorld& collision, std::vector<BridgeLine> bridges);

    PlacedProps(const PlacedProps&) = delete;
    PlacedProps& operator=(const PlacedProps&) = delete;

    /**
     * @brief Reads which props there are. They wait until `placeWaitingProps()`.
     * @param propsPath Prop placement file, or empty.
     * @param fencesPath Fence file, or empty.
     */
    void loadProps(const std::string& propsPath, const std::string& fencesPath, const PlantKinds& plantKinds);

    /// @name Single props that come and go while the game runs
    /// @{
    void put(const std::string& model, const PropPlacement& place); ///< It waits for its land as well.
    void take(const std::string& model);                            ///< All copies of that model.
    /// @}

    /** @brief Stands waiting props on the ground once the terrain under them has loaded. Returns the gates among them. */
    std::vector<Hung> placeWaitingProps();

    /** @brief Builds waiting bridges once the terrain at both ends has loaded. */
    void placeWaitingBridges();

    /** @brief Draws all of them with the current program. */
    void draw() const;

    /** @brief Draws their collision shapes with the current program. */
    void drawColliders() const;

    /** @brief One entry per kind of prop. More kinds may join at the end, so an index stays good. */
    std::vector<PropGroup>& groups() { return m_propGroups; }

    /**
     * @brief How steeply a gate must tilt up to pass over the ground it points across.
     * @param hinge World position of its origin.
     * @param yaw Degrees, as in PropPlacement.
     * @return Metres up per metre along it. Zero where the ground is level or falls away.
     */
    float gateTilt(const Model& gate, const glm::vec3& hinge, float yaw) const;

    /// World X and Z direction in which something with this yaw in degrees points along its X axis.
    static glm::vec2 directionOf(float yaw);

private:
    void addBridge(const BridgeLine& line);

    Land&                   m_land;
    CollisionWorld&         m_collision;
    std::vector<BridgeLine> m_waitingBridges; ///< Their terrain has not loaded yet.
    std::vector<PropGroup> m_propGroups; ///< One entry per kind of prop.
};
