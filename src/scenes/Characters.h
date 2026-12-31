/**
 * @file Characters.h
 * @brief The characters in the world, whoever moves them.
 */

#pragma once

#include "ecs/EntityManager.hpp"
#include "environment/Animal.h"
#include "environment/BallPhysics.h"
#include "environment/EyeBehaviour.h"

#include <SFML/System/Vector3.hpp>
#include <functional>
#include <glm/glm.hpp>
#include <optional>

class CollisionWorld;
class Land;

/**
 * @brief Brings characters into the world, and moves each as a ball. Figures gives them their bodies.
 *
 * There can be any number of them. It is up to a CharacterControl to say where one goes.
 * Everything it is made from must outlive it.
 */
class Characters
{
public:
    static constexpr float HEIGHT = 1.0f; ///< Metres, hair or cap included.

    Characters(EntityManager& entities, const Land& land, const CollisionWorld& collision);

    Characters(const Characters&) = delete;
    Characters& operator=(const Characters&) = delete;

    /** @brief Adds a character that stands on a point. */
    SoAEntityHandle add(int kind, float radius, const sf::Vector3f& feet, glm::vec2 ahead);

    /** @brief Takes a character out of the world. */
    void remove(SoAEntityHandle character);

    /** @brief Takes a character out of the physics, as when it climbs into a vehicle. It stays in the world. */
    void leavePhysics(SoAEntityHandle character);

    /**
     * @brief Moves everyone by a frame.
     * @param rider One to leave alone, as it goes where its vehicle goes.
     */
    void update(float dt, const std::optional<SoAEntityHandle>& rider);

    /** @brief What the eyes of characters go by. */
    struct EyesView
    {
        float daylight; ///< 0 at night, 1 in full daylight.
        std::function<std::optional<Animal::Joint>(SoAEntityHandle)> face; ///< Between the eyes, and which way the head is turned.
        std::function<void(const BallBody&, CEyes&)> direct; ///< Says where one looks, and in what mood.
    };

    /** @brief Moves the eyes of everyone who is on their own feet. */
    void updateEyes(float dt, const EyesView& view);

    BallPhysics& physics() { return m_physics; }

    EyeBehaviour m_eyeBehaviour; ///< Blinking, looking and expressions.

private:
    void joinPhysics(SoAEntityHandle character);

    EntityManager&        m_entityManager;
    const Land&           m_land;
    const CollisionWorld& m_collision;
    BallPhysics           m_physics;
};
