/**
 * @file Orbs.h
 * @brief The orbs that live on the land: creatures and fancies.
 */

#pragma once

#include "ecs/EntityManager.hpp"
#include "environment/Animal.h"
#include "environment/EyeBehaviour.h"
#include "environment/EyeReactions.h"
#include "environment/OrbBehaviour.h"
#include "environment/OrbMovement.h"
#include "environment/OrbPhysics.h"

#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief Brings orbs into the world, and lets them bounce, fly, swim and look around.
 *
 * Everything it is made from must outlive it.
 */
class Orbs
{
public:
    static constexpr float ORB_PHYSICS_RANGE = 1000.0f; ///< Metres from the player. Orbs further off only bob.
    static constexpr float CHARACTER_HEIGHT = 1.0f; ///< Metres, hair or cap included.

    /**
     * @param player Whom they gather around. It may be set later, before the first orb.
     * @param movementPath Orb movement file, or empty.
     * @param isDirected Whether an orb is moved by someone else, rather than by itself.
     */
    Orbs(EntityManager& entities, const Land& land, CollisionWorld& collision, const SoAEntityHandle& player,
         const std::string& movementPath, std::function<bool(SoAEntityHandle)> isDirected);

    Orbs(const Orbs&) = delete;
    Orbs& operator=(const Orbs&) = delete;

    /**
     * @brief Spawns stress-test batch of debug orb entities.
     * @param centre Hex coordinates to spread them around.
     */
    void spawnDebugOrbs(int count, sf::Vector2i centre);

    /**
     * @brief Spawns every orb fancy character in a row facing the player, then scatters the rest nearby.
     * @param centre Hex coordinates to scatter them around.
     */
    void spawnDebugFancy(int count, sf::Vector2i centre);

    /** @brief Drops new orb creatures in front of the player, to try out the physics. */
    void dropOrbs(int count);

    /** @brief Adds a character of the usual size that stands on a point. It is up to a CharacterControl to move it. */
    SoAEntityHandle addCharacter(int kind, const sf::Vector3f& feet, glm::vec2 ahead);

    /** @brief Takes a character out of the world. */
    void removeCharacter(SoAEntityHandle character);

    /** @brief Reads how each kind of orb gets around. Can be called again to pick up changes. */
    void loadOrbMovement();

    /**
     * @brief Bobs the orbs that are far off, and hands those that came near over to the physics.
     * @param rider One to leave alone, as it goes where its vehicle goes.
     * @return The creatures and then the fancies that are close enough to run into.
     */
    std::array<std::vector<SoAEntityHandle>, 2> bobAndJoin(float dt, const std::optional<SoAEntityHandle>& rider);

    /** @brief Hands an orb over to the physics, from where it is now. */
    void startOrbPhysics(SoAEntityHandle e, bool fancy);

    /** @brief Takes an orb out of the simulation. Another may take over its index. */
    void removeOrbBody(int index);

    /**
     * @brief Runs the orb physics and moves the orbs to match.
     * @param walker The player as the orbs feel them.
     */
    void updateOrbPhysics(float dt, const OrbPhysics::Player& walker);

    /** @brief Adds an orb creature or orb fancy to this frame's collisions. */
    void addOrbCollider(SoAEntityHandle e, bool fancy);

    /** @brief Sends every orb within a distance to where the player is now. */
    void callOrbs(float distance);

    /** @brief What the eyes of orbs react to. */
    struct EyesView
    {
        glm::vec3 playerFace;  ///< Where to look to meet the player's eyes.
        bool      playerWalks;
        float     daylight;    ///< 0 at night, 1 in full daylight.
        std::optional<glm::dvec3> character; ///< Centre of the one the player plays as.
        std::function<std::optional<Animal::Joint>(SoAEntityHandle)> face; ///< Between the eyes of one with a head of its own, and which way that is turned.
        std::function<void(const OrbBody&, CEyes&)> direct; ///< Says where an orb looks that someone else moves.
    };

    /** @brief Moves the eyes of the orbs near enough for it to show. */
    void updateOrbEyes(float dt, const EyesView& view);

    /** @brief Calls something with the eyes of every orb within a distance of the player. */
    template<typename F>
    void forEachEyesWithin(float distance, F&& touch)
    {
        const sf::Vector3f& player = m_entityManager.getTransform(m_player).pos;
        for (OrbBody& body : m_orbPhysics.bodies())
        {
            const glm::dvec3 offset = body.position - glm::dvec3(player.x, player.y, player.z);
            if (glm::dot(offset, offset) < distance * distance) touch(body, m_entityManager.getEyes(body.owner));
        }
    }

    OrbPhysics& physics() { return m_orbPhysics; }
    float       physicsMs() const { return m_orbPhysicsMs; } ///< Smoothed time it takes per frame.
    const std::vector<OrbMovement>& fancyMovements() const { return m_orbFancyMovements; } ///< By character.

    // Set in the overlay
    EyeBehaviour           m_eyeBehaviour; ///< Blinking, looking and expressions.
    bool                   m_orbsReact = true;        ///< Lets m_eyeReactions decide. The overlay turns it off to try things out.
    bool                   m_orbsWatchPlayer = false; ///< Orbs near the player keep looking at them. Set in the overlay.

private:
    /** @brief Updates vertical bobbing oscillation for orb fauna entity. */
    void updateOrbBobbing(SoAEntityHandle e, float dt);

    /** @brief Works out the shapes of the orbs, as the shaders draw them. */
    void buildOrbParts();

    /**
     * @brief Spawns an orb creature entity batch within specified hex coordinate bounds.
     * @param hexQ Axial Q hex coordinate center.
     * @param hexR Axial R hex coordinate center.
     * @param radius Dispersion radius around hex center.
     * @param bobRate Vertical bob oscillation frequency.
     * @param bobMagnitude Vertical bob oscillation magnitude.
     * @param eyes Eye component attributes for creature batch.
     * @param yaw Yaw rotation angle in degrees.
     * @param species Ocular species identifier mapping into `SpeciesUBO`.
     */
    void spawnOrbFauna(int hexQ, int hexR, float radius,
                      float bobRate = 2.0f, float bobMagnitude = 8.0f,
                      const CEyes& eyes = CEyes(), float yaw = 0.0f, int species = 0);

    /**
     * @brief Spawns one orb fancy character.
     * @param hexQ Axial Q hex coordinate.
     * @param hexR Axial R hex coordinate.
     * @param character Index of the character in orb_fancy.json.
     * @param radius Orb radius in metres; every part scales with it.
     * @param bobRate Vertical bob oscillation frequency.
     * @param bobMagnitude Vertical bob oscillation magnitude.
     * @param eyes Eye component attributes.
     * @param yawRad Yaw rotation angle in radians.
     */
    void spawnOrbFancy(int hexQ, int hexR, int character, float radius,
                       float bobRate, float bobMagnitude, const CEyes& eyes, float yawRad);

    static constexpr int   SPECIES_COUNT = 7; ///< Orb creature species, the first ones in species.json.

    EntityManager&         m_entityManager;
    const Land&            m_land;
    CollisionWorld&        m_collision;
    const SoAEntityHandle& m_player;
    std::function<bool(SoAEntityHandle)> m_isDirected;
    std::string            m_orbMovementPath;     ///< Orb movement file, or empty.
    std::vector<OrbMovement> m_orbMovements;      ///< By species.
    std::vector<OrbMovement> m_orbFancyMovements; ///< By character.
    std::vector<OrbPart>   m_orbParts;   ///< True shape of every orb creature.
    std::vector<std::vector<OrbPart>> m_orbFancyParts; ///< True shape of each fancy character.
    OrbPhysics             m_orbPhysics; ///< Bouncing of the orbs within ORB_PHYSICS_RANGE.
    OrbBehaviour           m_orbBehaviour; ///< What those orbs decide to do.
    EyeReactions           m_eyeReactions; ///< What they look at, and in what mood.
    float                  m_orbPhysicsMs = 0.0f; ///< Smoothed time it takes per frame.
};
