/**
 * @file Orbs.h
 * @brief The orbs that live on the land: creatures and fancies.
 */

#pragma once

#include "ecs/EntityManager.hpp"
#include "environment/OrbMovement.h"
#include "environment/OrbPhysics.h"

#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>
#include <glm/glm.hpp>
#include <string>
#include <vector>

class Land;

/**
 * @brief Brings orbs into the world, and knows their shapes and how each kind gets around.
 *
 * Everything it is made from must outlive it.
 */
class Orbs
{
public:
    static constexpr float CHARACTER_HEIGHT = 1.0f; ///< Metres, hair or cap included.

    /**
     * @param player Whom they gather around. It may be set later, before the first orb.
     * @param movementPath Orb movement file, or empty.
     */
    Orbs(EntityManager& entities, const Land& land, const SoAEntityHandle& player, const std::string& movementPath);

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

    /** @brief Reads how each kind of orb gets around. Can be called again to pick up changes. */
    void loadOrbMovement();

    const std::vector<OrbPart>&              parts() const { return m_orbParts; }           ///< True shape of every orb creature.
    const std::vector<std::vector<OrbPart>>& fancyParts() const { return m_orbFancyParts; } ///< By character.
    const std::vector<OrbMovement>&          movements() const { return m_orbMovements; }   ///< By species.
    const std::vector<OrbMovement>&          fancyMovements() const { return m_orbFancyMovements; } ///< By character.

private:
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
    const SoAEntityHandle& m_player;
    std::string            m_orbMovementPath;     ///< Orb movement file, or empty.
    std::vector<OrbMovement> m_orbMovements;      ///< By species.
    std::vector<OrbMovement> m_orbFancyMovements; ///< By character.
    std::vector<OrbPart>   m_orbParts;   ///< True shape of every orb creature.
    std::vector<std::vector<OrbPart>> m_orbFancyParts; ///< True shape of each fancy character.
};
