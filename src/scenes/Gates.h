/**
 * @file Gates.h
 * @brief The gates in the fences, which can be opened and closed.
 */

#pragma once

#include "environment/CollisionWorld.h"
#include "scenes/PlacedProps.h"

#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

class OrbPhysics;

/**
 * @brief Swings gates. One waits while a player or an orb blocks it.
 *
 * Everything it is made from must outlive it.
 */
class Gates
{
public:
    /** @brief A gate that the player can open and close. */
    struct Gate
    {
        std::size_t group;     ///< In the groups of the props.
        std::size_t index;     ///< In that group's placed copies.
        std::vector<std::uint32_t> shapes; ///< In the collision world, one per collider of its model.
        glm::vec3   hinge;     ///< World position.
        float       length;    ///< Metres from the hinge to the far end.
        float       closedYaw; ///< Degrees, as in PropPlacement.
        float       angle;     ///< Degrees it is open: positive towards the back of the fence, negative towards the front.
        float       target;    ///< Angle it swings to.
        float       speed = 0.0f; ///< Degrees per second, always positive.
    };

    /** @brief Someone on foot or in a vehicle, who may stand in the way. */
    struct Passer
    {
        sf::Vector2f         position; ///< World X and Z.
        CollisionWorld::Body body;
    };

    Gates(PlacedProps& props, CollisionWorld& collision, OrbPhysics& orbPhysics)
        : m_props(props), m_collision(collision), m_orbPhysics(orbPhysics) {}

    Gates(const Gates&) = delete;
    Gates& operator=(const Gates&) = delete;

    /** @brief Takes over gates that were just put up. */
    void hang(std::vector<PlacedProps::Hung> hung);

    /**
     * @brief Opens or closes the nearest gate ahead of someone.
     * @param from Where they stand.
     * @param ahead World X and Z direction they look in.
     * @param reach Metres.
     * @return `false` if none is within reach.
     */
    bool useGate(const glm::vec3& from, glm::vec2 ahead, float reach);

    /**
     * @brief Swings the gates that are on their way. One waits while something blocks it.
     * @param player Nobody while the player counts as an orb.
     */
    void updateGates(float dt, const std::optional<Passer>& player);

private:
    /// Puts a gate at an angle, turning at a speed in degrees per second towards larger angles.
    void turnGate(Gate& gate, float angle, float turning);

    PlacedProps&      m_props;
    CollisionWorld&   m_collision;
    OrbPhysics&       m_orbPhysics;
    std::vector<Gate> m_gates;
};
