/**
 * @file OnFoot.h
 * @brief The player on their own two feet, seen through their own eyes: walking, swimming and diving.
 */

#pragma once

#include "ecs/SoAEntityManager.hpp"
#include "renderer/Camera.h"

#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

class CollisionWorld;
class EntityManager;
class Land;
class SeaSounds;
class Splashes;

/**
 * @brief Moves the player entity while they don't play as a character. Everything it is made from must outlive it.
 */
class OnFoot
{
public:
    /**
     * @brief Player motion and initial spawn properties.
     */
    struct PlayerConfig
    {
        float MOVE_SPEED;     ///< Movement speed in units per second.
        float ROTATION_SPEED; ///< Turn/yaw rotation rate scalar.
        float HEIGHT_OFFSET;  ///< Vertical offset above ground surface.
        float EYE_OFFSET;     ///< Camera eye elevation relative to player root.
        int POSITION_X;       ///< Initial X grid coordinate for spawn.
        int POSITION_Z;       ///< Initial Z grid coordinate for spawn.
    };

    OnFoot(EntityManager& entities, const Land& land, const CollisionWorld& collision, Splashes& splashes, SeaSounds& seaSounds,
           const SoAEntityHandle& player, const SoAEntityHandle& camera, const PlayerConfig& config);

    OnFoot(const OnFoot&) = delete;
    OnFoot& operator=(const OnFoot&) = delete;

    /**
     * @brief Processes player input vectors to handle movement and rotation.
     * @param looked How far the view turns in this frame to the right and down, in pixels of the mouse.
     */
    void handlePlayerMovement(sf::Vector2f looked, float dt);

    /**
     * @brief Lets everything that walks fall, slide along what is in its way, and stand on the ground.
     * @param movesPlayer Whether the player is one of them.
     */
    void moveBodies(bool movesPlayer, float dt);

    /** @brief Evaluates player gait state and triggers footstep audio events. */
    void sGaitAndFootsteps(float dt);

    /** @brief Puts the camera where the eyes are. */
    void updateCamera(float dt, const Camera::Lens& lens);

    /** @brief Stands still and upright from now on, because a character takes over. */
    void giveUp();

    float eyeHeight() const; ///< Metres above the position of the player.

private:
    /** @brief Works out how deep the player stands in the water, and whether they swim. */
    void checkPlayerDepth();

    /** @brief Lets the player float on the waves and swim. */
    void swim(const sf::Vector3f& forward, float dt);

    EntityManager&         m_entityManager;
    const Land&            m_land;
    const CollisionWorld&  m_collision;
    Splashes&              m_splashes;
    SeaSounds&             m_seaSounds;
    const SoAEntityHandle& m_player;
    const SoAEntityHandle& m_camera;
    const PlayerConfig&    m_playerConfig;

    sf::Vector3f m_cameraBobOffset{0.f, 0.f, 0.f}; ///< Offset vector applied for camera view bobbing.
    float m_bobLag                  = 0.16f;  ///< Smoothing interpolation factor for camera bobbing $[0, 1]$.
    float m_crouchFactor            = 0.0f;   ///< Crouch interpolation state scalar $[0 = \text{standing}, 1 = \text{crouched}]$.
    bool                          m_isDiving      = false;              ///< The player swims below the surface.
    float                         m_diveFactor    = 0.0f;               ///< 0 upright, 1 stretched out in the water.
    bool                          m_eyesUnder     = false;              ///< Until they have come up all the way after a dive.
    float                         m_eyeLift       = 0.0f;               ///< Metres that waves hold them up by.
};
