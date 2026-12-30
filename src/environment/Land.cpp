#include "environment/Land.h"
#include "core/WorldCoordinates.hpp"
#include "environment/CollisionWorld.h"
#include "environment/TerrainStreamer.h"
#include "renderer/WaterSurface.h"

#include <algorithm>
#include <cmath>
#include <limits>

Land::Land(const Topography::TerrainContext& context, const TerrainStreamer& terrain, const CollisionWorld& solid,
           const WaterSurface& water, const float& seaLevel)
    : m_context(context), m_terrain(terrain), m_collision(solid), m_water(water), m_seaLevel(seaLevel)
{
}

bool Land::isLoaded(float x, float z) const
{
    namespace WCS = WorldCoordinates::Square;
    return m_terrain.getTileData(WCS::worldPosToAbsoluteTile({ x, z }, m_terrain.getOriginTile())) != nullptr;
}

float Land::highestSea() const
{
    return m_seaLevel + m_water.highestWave();
}

std::optional<Bridge::Deck> Land::deckBelow(const glm::vec3& place) const
{
    constexpr float STEP = 0.5f; // Metres below the top of the deck from which one still gets onto it
    std::optional<Bridge::Deck> highest; // Road bridges may lie above each other
    const auto consider = [&](const auto& bridge)
    {
        const auto deck = bridge.deckAt({ place.x, place.z });
        if (deck && place.y > deck->height - STEP && (!highest || deck->height > highest->height)) highest = deck;
    };
    std::ranges::for_each(m_bridges, consider);
    std::ranges::for_each(m_roadBridges, consider);
    if (highest && highest->height <= heightAt(place.x, place.z)) return std::nullopt;
    return highest;
}

std::optional<Bridge::Deck> Land::standBelow(const glm::vec3& place) const
{
    std::optional<Bridge::Deck> stand = deckBelow(place);
    const auto top = m_collision.topAt({ place.x, place.z }, place.y);
    if (top && top->height > (stand ? stand->height : heightAt(place.x, place.z))) stand = Bridge::Deck{ top->height, top->normal };
    return stand;
}

float Land::toBridge(float x, float z) const
{
    float nearest = Roads::RANGE;
    for (const RoadBridge& bridge : m_roadBridges) nearest = std::min(nearest, bridge.toEdge({ x, z }, Roads::RANGE));
    return nearest;
}

float Land::ceilingAt(const glm::vec3& place) const
{
    float lowest = std::numeric_limits<float>::max();
    const auto stand = deckBelow(place);
    const auto consider = [&](const auto& bridge, float thickness)
    {
        const auto deck = bridge.deckAt({ place.x, place.z });
        if (deck && place.y < deck->height && (!stand || deck->height > stand->height + 2.0f * thickness)) // Not the one it stands on, or one beside that
            lowest = std::min(lowest, deck->height - thickness);
    };
    for (const Bridge& bridge : m_bridges) consider(bridge, Bridge::THICKNESS);
    for (const RoadBridge& bridge : m_roadBridges) consider(bridge, bridge.thickness());
    return lowest;
}

float Land::cameraFloorAt(float x, float z, const glm::vec3& subject) const
{
    constexpr float NEAR = 30.0f, ASIDE = 8.0f;  // Metres past an end, and to either side
    constexpr float BELOW = 0.8f, ABOVE = 5.0f;  // Metres from the deck
    float floor = heightAt(x, z);
    for (const Bridge& bridge : m_bridges)
    {
        const glm::vec2 on = { subject.x, subject.z }, at = bridge.locate(on);
        const float     above = subject.y - bridge.heightBeside(on);
        if (above < -BELOW || above > ABOVE || at.x < -NEAR || at.x > bridge.length() + NEAR || std::abs(at.y) > ASIDE) continue;

        // For someone on the deck it goes on to either side, or the camera would sink as soon as they look across it
        if (bridge.deckAt(on)) floor = std::max(floor, bridge.heightBeside({ x, z }));
        else if (const auto deck = bridge.deckAt({ x, z })) floor = std::max(floor, deck->height);
    }
    for (const RoadBridge& bridge : m_roadBridges)
    {
        const glm::vec2 on = { subject.x, subject.z };
        if (bridge.toEdge(on, ASIDE) >= ASIDE) continue;
        const float above = subject.y - bridge.heightBeside(on);
        if (above < -BELOW || above > ABOVE) continue;
        if (bridge.deckAt(on) && bridge.toEdge({ x, z }, NEAR) < NEAR) floor = std::max(floor, bridge.heightBeside({ x, z }));
        else if (const auto deck = bridge.deckAt({ x, z })) floor = std::max(floor, deck->height);
    }
    return floor;
}

OrbPhysics::Water::Surface Land::seaAt(float x, float z) const
{
    const WaterSurface::Point point = m_water.surfaceAt({ x, z }, m_seaLevel - heightAt(x, z), m_seaLevel);
    return { m_seaLevel + point.height, point.normal, point.velocity };
}
