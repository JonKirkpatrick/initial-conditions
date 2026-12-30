/**
 * @file Land.h
 * @brief How high things are: the ground, bridges and boulders to stand on, and the water.
 */

#pragma once

#include "environment/Bridge.h"
#include "environment/OrbPhysics.h"
#include "environment/RoadBridge.h"
#include "environment/Topography.h"

#include <glm/glm.hpp>
#include <optional>
#include <vector>

class CollisionWorld;
class WaterSurface;

/**
 * @brief Answers how high it is at a place.
 *
 * Everything it is made from must outlive it.
 */
class Land
{
public:
    /**
     * @param solid Boulders and other shapes that can be stood on.
     * @param seaLevel Height of the sea without waves. It may change.
     */
    Land(const Topography::TerrainContext& context, const TerrainStreamer& terrain, const CollisionWorld& solid,
         const WaterSurface& water, const float& seaLevel);

    Land(const Land&) = delete;
    Land& operator=(const Land&) = delete;

    /** @brief Whether the terrain there is known yet. Until then it counts as deep sea. */
    bool isLoaded(float x, float z) const;

    /** @brief Which part of the world there is terrain for. */
    const TerrainManifest& manifest() const { return m_terrain.getManifest(); }

    /** @brief Adds a bridge to stand on. */
    void addBridge(const Bridge& bridge) { m_bridges.push_back(bridge); }
    void addBridge(const RoadBridge& bridge) { m_roadBridges.push_back(bridge); }

    /**
     * @brief Queries terrain height elevation at world XZ coordinates.
     * @param x World space X position coordinate.
     * @param z World space Z position coordinate.
     * @return Elevation height in meters.
     */
    float heightAt(float x, float z) const {
        return Topography::heightAt(m_context, sf::Vector2f(x, z));
    }

    /** @brief Metres to the edge of the nearest road, negative on it. Tells no more than Roads::RANGE. */
    /** @brief What covers the land, as a number of Cover. */
    std::uint8_t coverAt(float x, float z) const { return Topography::coverAt(m_context, sf::Vector2f(x, z)); }
    float toRoad(float x, float z) const { return Topography::toRoad(m_context, sf::Vector2f(x, z)); }

    /** @brief The same for the nearest bridge that carries a road, seen from above. */
    float toBridge(float x, float z) const;

    /**
     * @brief Queries terrain surface normal vector at world XZ coordinates.
     * @param x World space X position coordinate.
     * @param z World space Z position coordinate.
     * @return Normalized 3D surface normal vector.
     */
    sf::Vector3f normalAt(float x, float z) const {
        return Topography::normalAt(m_context, sf::Vector2f(x, z));
    }

    /// The deck of a bridge that carries whatever is at a place. Something below the deck only has the terrain.
    std::optional<Bridge::Deck> deckBelow(const glm::vec3& place) const;

    /// The same for a bridge or a boulder, whichever is higher.
    std::optional<Bridge::Deck> standBelow(const glm::vec3& place) const;

    /// Height of what there is to stand on for something at a height of `from`: a bridge, a boulder or the terrain.
    float floorAt(float x, float from, float z) const {
        const auto stand = standBelow({ x, from, z });
        return stand ? stand->height : heightAt(x, z);
    }

    /// Normal of the same.
    glm::vec3 floorNormalAt(float x, float from, float z) const {
        const auto stand = standBelow({ x, from, z });
        if (stand) return stand->normal;
        const sf::Vector3f normal = normalAt(x, z);
        return { normal.x, normal.y, normal.z };
    }

    /// Height of the underside of a bridge above a place, or far up.
    float ceilingAt(const glm::vec3& place) const;

    /// What the follow camera takes for the ground while it looks at something at a place.
    float cameraFloorAt(float x, float z, const glm::vec3& subject) const;

    /** @brief The surface of the water at a place, waves included: a lake or river, or else the sea, which carries on below the land. */
    OrbPhysics::Water::Surface seaAt(float x, float z) const;

    /** @brief Height of the sea without waves. */
    float seaLevel() const { return m_seaLevel; }

    /** @brief Height that no wave goes above. */
    float highestSea() const;

    /** @brief Height of the water at a place without waves: of a lake or river, or else of the sea. */
    float stillWaterAt(float x, float z) const;

    /** @brief Height that no wave goes above at a place. */
    float highestWaterAt(float x, float z) const;

    /** @brief Whether a lake or river is there, or would be if its bank were not in the way. */
    bool isInland(float x, float z) const { return inlandAt(x, z).has_value(); }

private:
    /** @brief The lake or river at a place, if it is higher than the sea. */
    std::optional<Topography::Inland> inlandAt(float x, float z) const;

    Topography::TerrainContext m_context;
    const TerrainStreamer&     m_terrain;
    const CollisionWorld&      m_collision;
    const WaterSurface&        m_water;
    const float&               m_seaLevel;
    std::vector<Bridge>        m_bridges;
    std::vector<RoadBridge>    m_roadBridges;
};
