/**
 * @file Land.h
 * @brief How high things are: the ground, bridges and boulders to stand on, and the water.
 */

#pragma once

#include "environment/Bridge.h"
#include "environment/BallPhysics.h"
#include "environment/RoadRibbon.h"
#include "environment/Topography.h"

#include <glm/glm.hpp>
#include <optional>
#include <utility>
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

    /** @brief The roads, to stand on. */
    void setRibbons(RoadRibbons ribbons) { m_ribbons = std::move(ribbons); }
    const RoadRibbons& ribbons() const { return m_ribbons; }

    /**
     * @brief Queries terrain height elevation at world XZ coordinates.
     * @param x World space X position coordinate.
     * @param z World space Z position coordinate.
     * @return Elevation height in meters.
     */
    float heightAt(float x, float z) const {
        return Topography::heightAt(m_context, sf::Vector2f(x, z));
    }

    /** @brief What covers the land, as a number of Cover. */
    std::uint8_t coverAt(float x, float z) const { return Topography::coverAt(m_context, sf::Vector2f(x, z)); }

    /** @brief Metres to the edge of the nearest road, negative on it. Tells no more than Roads::RANGE. */
    float toRoad(float x, float z) const { return Topography::toRoad(m_context, sf::Vector2f(x, z)); }

    /** @brief The same for the nearest ribbon of a road, seen from above: bridges too, which the tiles leave out. */
    float toRibbon(float x, float z) const { return m_ribbons.toEdge({ x, z }, Roads::RANGE); }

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

    /// Where to put something new down: on a road that lies on the land rather than inside it, but not up on a bridge.
    float groundAt(float x, float z) const { return floorAt(x, heightAt(x, z) + ROAD, z); }
    glm::vec3 groundNormalAt(float x, float z) const { return floorNormalAt(x, heightAt(x, z) + ROAD, z); }

    /// Height of the underside of a bridge above a place, or far up.
    float ceilingAt(const glm::vec3& place) const;

    /// What the follow camera takes for the ground while it looks at something at a place.
    float cameraFloorAt(float x, float z, const glm::vec3& subject) const;

    /** @brief The surface of the water at a place, waves included: a lake or river, or else the sea, which carries on below the land. */
    BallPhysics::Water::Surface seaAt(float x, float z) const;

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
    static constexpr float ROAD = 1.0f; ///< Metres that the top of a road may be above the land it lies on.

    /** @brief The lake or river at a place, if it is higher than the sea. */
    std::optional<Topography::Inland> inlandAt(float x, float z) const;

    Topography::TerrainContext m_context;
    const TerrainStreamer&     m_terrain;
    const CollisionWorld&      m_collision;
    const WaterSurface&        m_water;
    const float&               m_seaLevel;
    std::vector<Bridge>        m_bridges;
    RoadRibbons                m_ribbons;
};
