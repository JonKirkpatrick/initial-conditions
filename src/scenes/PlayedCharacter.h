/**
 * @file PlayedCharacter.h
 * @brief The character that a player plays as, with its camera and headlamp.
 */

#pragma once

#include "ecs/SoAEntityManager.hpp"
#include "environment/CharacterControl.h"
#include "environment/Figure.h"
#include "renderer/Camera.h"
#include "renderer/FollowCamera.h"

#include <glm/glm.hpp>

class CollisionWorld;
class EntityManager;
class Land;
class Characters;
struct CInput;

/**
 * @brief One of the characters, in the hands of a player.
 *
 * While they play as it, the player entity goes wherever the character does. It knows nothing about vehicles.
 * Everything it is made from must outlive it.
 */
class PlayedCharacter
{
public:
    /** @param kind Which one they get first, as its index in characters.json. */
    PlayedCharacter(EntityManager& entities, const Land& land, const CollisionWorld& collision, Characters& characters,
                    const SoAEntityHandle& player, const SoAEntityHandle& camera, int kind);

    PlayedCharacter(const PlayedCharacter&) = delete;
    PlayedCharacter& operator=(const PlayedCharacter&) = delete;

    /**
     * @brief Hands a character over to the player. The camera still has to be placed.
     * @param moves How it gets about.
     */
    void playAs(SoAEntityHandle character, int kind, const CharacterControl::Settings& moves);

    /** @brief Takes the character away and leaves the player standing there. */
    void leaveCharacter();

    /**
     * @brief Turns the player's input into hops, jumps and rolls.
     * @param turn Radians clockwise that the mouse turns it, unless the camera orbits. Then it goes where the camera sees it pushed.
     */
    void steerCharacter(const CInput& input, float turn, float dt);

    /** @brief Metres that a diver is below the surface. Otherwise 0. */
    float depth() const;

    /** @brief Plays the sounds of its feet, if it has any. */
    void hearSteps(const std::vector<Figure::Step>& steps) const;

    /** @brief Moves the player entity to where the physics left the character. */
    void followCharacter();

    /** @brief What the camera has to know about the character. */
    FollowCamera::Subject characterSubject() const;

    /**
     * @brief Points the camera at the character from behind, and its headlamp ahead.
     * @param subject What it does.
     * @param filmed The same, as the camera should see it.
     */
    void updateFollowCamera(float dt, const FollowCamera::Subject& subject, const FollowCamera::Subject& filmed, const Camera::Lens& lens);

    glm::vec3 lampPlace() const; ///< On top of its head.
    glm::vec3 lampBeam() const;  ///< Points where it faces and slightly down at the ground.

    bool            playsCharacter() const { return m_playsCharacter; }
    SoAEntityHandle character() const { return m_character; } ///< Only while they play as one.
    int             kind() const { return m_characterKind; }

    // Their settings can be changed in the overlay
    CharacterControl m_characterControl;
    FollowCamera     m_followCamera;

private:
    EntityManager&         m_entityManager;
    const Land&            m_land;
    const CollisionWorld&  m_collision;
    Characters&                  m_characters;
    const SoAEntityHandle& m_player;
    const SoAEntityHandle& m_camera;

    bool             m_playsCharacter = false; ///< Third person, as one of the characters. Otherwise first person, on foot.
    int              m_characterKind  = 0;     ///< Which one, as its index in characters.json.
    SoAEntityHandle  m_character;              ///< Only while m_playsCharacter.
    bool             m_hopsLeft = false;          ///< Which of the two footstep sounds the last hop made.
    float            m_soaring   = 0.0f;          ///< 0 to 1: how much the camera looks along its flight, on wings.
    float            m_lampYaw   = 0.0f;          ///< Radians, counter-clockwise from north. Where the headlamp of the character points.
    float            m_lampSlope = 0.0f;          ///< Metres it rises per metre, to follow the ground.
};
