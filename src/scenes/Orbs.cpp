#include "scenes/Orbs.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "environment/Heading.h"
#include "environment/Land.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <random>
#include <set>
#include <unordered_set>

namespace WCH = WorldCoordinates::Hex;

Orbs::Orbs(EntityManager& entities, const Land& land, const SoAEntityHandle& player, const std::string& movementPath)
    : m_entityManager(entities), m_land(land), m_player(player), m_orbMovementPath(movementPath)
{
    buildOrbParts();
    loadOrbMovement();
}

void Orbs::buildOrbParts()
{
    // As in orbCompound.glsl, on engine axes: x = right, y = up, -z = forward
    m_orbParts = {
        { glm::vec3(0.0f), glm::mat3(1.0f) },
        { {  0.35f, 0.35f, -0.78f }, glm::mat3(0.22f) },
        { { -0.35f, 0.35f, -0.78f }, glm::mat3(0.22f) },
    };

    // As in orbFancyCompound.glsl, whose axes are x = forward, y = left, z = up
    const glm::mat3 toEngine(glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const int characters = Assets::Instance().getOrbFancyUBO().count();
    m_orbFancyParts.clear();
    for (int i = 0; i < characters; ++i)
    {
        const OrbFancyShape& shape = Assets::Instance().getOrbFancyShape(i);
        const auto part = [&](const glm::vec3& at, const glm::mat3& rotation, const glm::vec3& scale) -> OrbPart
        {
            const glm::mat3 axes = toEngine * rotation;
            return { toEngine * at, { axes[0] * scale.x, axes[1] * scale.y, axes[2] * scale.z } };
        };

        const glm::mat3 unrotated(1.0f);
        const float c = std::cos(shape.partCentreAndPitch.w), s = std::sin(shape.partCentreAndPitch.w);
        const glm::mat3 pitch(c, 0.0f, -s,   0.0f, 1.0f, 0.0f,   s, 0.0f, c);
        const glm::vec3 eye(shape.eyeCentreAndSpecies);
        const glm::vec3 eyeScale(shape.bodyScaleAndEyeRadius.w);

        m_orbFancyParts.push_back({
            part(glm::vec3(0.0f), unrotated, glm::vec3(shape.bodyScaleAndEyeRadius)),
            part(glm::vec3(shape.partCentreAndPitch), pitch, glm::vec3(shape.partScale)),
            part(eye, unrotated, eyeScale),
            part({ eye.x, -eye.y, eye.z }, unrotated, eyeScale),
        });
    }
}

void Orbs::loadOrbMovement()
{
    OrbMovements loaded;
    if (!m_orbMovementPath.empty()) loaded = loadOrbMovements(m_orbMovementPath);

    const auto take = [&](const std::string& name)
    {
        const auto it = loaded.find(name);
        if (it == loaded.end())
        {
            std::cerr << "No orb movement for " << name << "; using the defaults" << std::endl;
            return OrbMovement{};
        }
        const OrbMovement movement = it->second;
        loaded.erase(it);
        return movement;
    };

    const Assets& assets = Assets::Instance();
    m_orbMovements.clear();
    m_orbFancyMovements.clear();
    for (int i = 0; i < SPECIES_COUNT; ++i) m_orbMovements.push_back(take(assets.getSpeciesName(i)));
    for (int i = 0; i < assets.getOrbFancyUBO().count(); ++i)
    {
        m_orbFancyMovements.push_back(take(assets.getOrbFancyName(i)));
    }
    for (const auto& [name, movement] : loaded)
        std::cerr << m_orbMovementPath << ": there is no orb called " << name << std::endl;
}

SoAEntityHandle Orbs::addCharacter(int kind, const sf::Vector3f& feet, glm::vec2 ahead)
{
    float top = 0.0f; // Radii above the centre
    for (const OrbPart& part : m_orbFancyParts.at(kind))
        top = std::max(top, part.centre.y + glm::length(glm::vec3(part.semiAxes[0].y, part.semiAxes[1].y, part.semiAxes[2].y)));
    const float radius = CHARACTER_HEIGHT / (1.0f + top);

    CTransform3D t(feet + sf::Vector3f(0.0f, radius, 0.0f));
    t.setOrientation(Heading::facing(ahead));

    const SoAEntityHandle character = m_entityManager.addEntity("orbFancy");
    m_entityManager.addTransform(character, t);
    m_entityManager.addOrb(character, COrb(radius));
    m_entityManager.addBob(character, CBob(0.0f, 0.0f, 0.0f));
    m_entityManager.addEyes(character, CEyes());
    m_entityManager.getOrb(character).speciesIdx = kind;
    return character;
}

void Orbs::spawnOrbFauna(int hexQ, int hexR, float radius,
                                   float bobRate, float bobMagnitude,
                                   const CEyes& eyes,
                                   float yawRad, int species)
{
    const sf::Vector2f groundXZ = WCH::hexToWorld(hexQ, hexR);
    const float        groundY  = m_land.heightAt(groundXZ.x, groundXZ.y);
    const float        hoverY   = groundY + radius;

    CTransform3D t(sf::Vector3f(groundXZ.x, hoverY, groundXZ.y));
    
    float yawDeg = yawRad * (180.f / 3.14159265f);
    t.setRotation(0.0f, yawDeg, 0.0f);

    m_entityManager.queueSpawn("orb", [=](SoAEntityHandle orb, EntityManager& em) 
    {
        em.addTransform(orb, t);
        em.addOrb(orb, COrb(radius));
        em.addBob(orb, CBob(bobRate, bobMagnitude, 0.0f));
        em.addEyes(orb, eyes);
        em.getOrb(orb).speciesIdx = species;
    });
}

void Orbs::spawnDebugOrbs(int count, sf::Vector2i centre)
{
    if (count <= 0) return;

    std::mt19937 rng(1337);

    // Fast 64-bit key for hex positions
    auto posToKey = [](int q, int r) -> uint64_t {
        constexpr int64_t OFFSET = 32768LL;
        return (static_cast<uint64_t>(q + OFFSET) << 32) |
               static_cast<uint64_t>(r + OFFSET);
    };

    std::unordered_set<uint64_t> occupied;

    // Hex cells within distance < 3
    const std::vector<std::pair<int, int>> neighborOffsets = {
        { 0,  0},
        { 1,  0}, { 1, -1}, { 0, -1}, {-1,  0}, {-1,  1}, { 0,  1},
        { 2,  0}, { 2, -1}, { 2, -2}, { 1, -2}, { 0, -2},
        {-1, -1}, {-2,  0}, {-2,  1}, {-2,  2}, {-1,  2}, { 0,  2}, { 1,  1}
    };

    auto isTooClose = [&](int q, int r) -> bool {
        for (const auto& [dq, dr] : neighborOffsets) {
            uint64_t key = posToKey(q + dq, r + dr);
            if (occupied.contains(key)) {
                return true;
            }
        }
        return false;
    };

    // Original distributions
    std::uniform_int_distribution<int> hexDist(-7500, 7500);
    std::uniform_real_distribution<float> radiusDist(0.2f, 1.5f);
    std::uniform_real_distribution<float> bobRateDist(0.2f, 1.0f);
    std::uniform_real_distribution<float> bobMagDist(0.05f, 0.5f);
    std::uniform_real_distribution<float> gazeDist(-1.0f, 1.0f);
    std::uniform_real_distribution<float> dilationDist(0.5f, 1.0f);
    std::uniform_real_distribution<float> closureDist(0.0f, 0.0f);
    std::uniform_real_distribution<float> yawDist(0.0f, 2.0f * 3.141592f);
    std::uniform_int_distribution<int> speciesDist(0, SPECIES_COUNT - 1);

    const int centerQ = centre.x;
    const int centerR = centre.y;

    int spawned = 0;
    int attempts = 0;
    const int maxAttempts = count * 50;

    while (spawned < count && attempts < maxAttempts)
    {
        ++attempts;

        int hexQ = hexDist(rng) + centerQ;
        int hexR = hexDist(rng) + centerR;

        // === NEW: Height filter ===
        sf::Vector2f worldPos = WCH::hexToWorld(hexQ, hexR);
        float height = m_land.heightAt(worldPos.x, worldPos.y);

        if (height <= m_land.seaLevel() + 1.5f) {
            continue;
        }

        // Spatial check
        if (isTooClose(hexQ, hexR)) continue;

        // Accept position
        occupied.insert(posToKey(hexQ, hexR));

        float radius = radiusDist(rng);
        float bobRate = bobRateDist(rng);
        float bobMag = bobMagDist(rng);
        float yaw = yawDist(rng);
        int species = speciesDist(rng);

        sf::Vector2f gazeDirection = { gazeDist(rng), gazeDist(rng) };
        float length = std::sqrt(gazeDirection.x * gazeDirection.x + gazeDirection.y * gazeDirection.y);
        if (length > 0.0f) {
            gazeDirection.x /= length;
            gazeDirection.y /= length;
        }

        CEyes eyes;
        eyes.gazeDirection = gazeDirection;
        eyes.pupilDilation = dilationDist(rng);
        eyes.eyelidClosure = closureDist(rng);

        spawnOrbFauna(hexQ, hexR, radius, bobRate, bobMag, eyes, yaw, species);
        ++spawned;
    }
}

void Orbs::spawnOrbFancy(int hexQ, int hexR, int character, float radius,
                                  float bobRate, float bobMagnitude,
                                  const CEyes& eyes, float yawRad)
{
    const sf::Vector2f groundXZ = WCH::hexToWorld(hexQ, hexR);
    const float        hover    = Assets::Instance().getOrbFancyHover(character) * radius;

    // updateOrbBobbing() keeps the height up to date from here on
    CTransform3D t(sf::Vector3f(groundXZ.x, m_land.heightAt(groundXZ.x, groundXZ.y) + radius + hover, groundXZ.y));
    t.setRotation(0.0f, glm::degrees(yawRad), 0.0f);

    m_entityManager.queueSpawn("orbFancy", [=](SoAEntityHandle orb, EntityManager& em)
    {
        em.addTransform(orb, t);
        em.addOrb(orb, COrb(radius));
        em.addBob(orb, CBob(bobRate, bobMagnitude, 0.0f));
        em.addEyes(orb, eyes);
        em.getOrb(orb).speciesIdx = character;
        em.getOrb(orb).hover      = hover;
    });
}

void Orbs::spawnDebugFancy(int count, sf::Vector2i centre)
{
    const int numCharacters = Assets::Instance().getOrbFancyUBO().count();
    if (count <= 0 || numCharacters == 0) return;

    // One of each in a row ahead of the player, who starts out looking towards -Z
    constexpr float ROW_DISTANCE = 12.0f;
    constexpr float ROW_SPACING  = 5.0f;  // Room for the bird's wings

    const sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    const int rowCount = std::min(count, numCharacters);
    for (int i = 0; i < rowCount; ++i)
    {
        const float x = playerPos.x + (i - (rowCount - 1) * 0.5f) * ROW_SPACING;
        const sf::Vector2i hex = WCH::worldToHex(x, playerPos.z - ROW_DISTANCE);
        spawnOrbFancy(hex.x, hex.y, i, 1.0f, 0.3f, 0.1f, CEyes(), glm::pi<float>());
    }

    // The rest are scattered within a few hundred metres, so they are easy to find
    constexpr int HEX_RANGE    = 250;
    constexpr int HEX_CELL     = 6;     // At most one per cell of this many hexes
    constexpr int CLEAR_RADIUS = 20;    // Keeps the row and the player's start free

    std::mt19937 rng(4242);
    std::uniform_int_distribution<int>    cellDist(-HEX_RANGE / HEX_CELL, HEX_RANGE / HEX_CELL);
    std::uniform_int_distribution<int>    characterDist(0, numCharacters - 1);
    std::uniform_real_distribution<float> radiusDist(0.3f, 1.2f);
    std::uniform_real_distribution<float> bobRateDist(0.2f, 1.0f);
    std::uniform_real_distribution<float> bobMagDist(0.05f, 0.5f);
    std::uniform_real_distribution<float> gazeDist(-0.7f, 0.7f);
    std::uniform_real_distribution<float> dilationDist(0.5f, 1.0f);
    std::uniform_real_distribution<float> closureDist(0.0f, 0.4f);
    std::uniform_real_distribution<float> yawDist(0.0f, glm::two_pi<float>());

    std::set<std::pair<int, int>> occupied;
    int spawned = rowCount;
    for (int attempts = count * 50; spawned < count && attempts > 0; --attempts)
    {
        const int cellQ = cellDist(rng), cellR = cellDist(rng);
        const int dq = cellQ * HEX_CELL, dr = cellR * HEX_CELL;
        if (std::max({ std::abs(dq), std::abs(dr), std::abs(dq + dr) }) < CLEAR_RADIUS) continue;

        const int hexQ = centre.x + dq;
        const int hexR = centre.y + dr;
        const sf::Vector2f worldPos = WCH::hexToWorld(hexQ, hexR);
        if (m_land.heightAt(worldPos.x, worldPos.y) <= m_land.seaLevel() + 1.5f) continue;
        if (!occupied.emplace(cellQ, cellR).second) continue;

        CEyes eyes;
        eyes.gazeDirection = { gazeDist(rng), gazeDist(rng) };
        eyes.pupilDilation = dilationDist(rng);
        eyes.eyelidClosure = closureDist(rng);

        const int   character = characterDist(rng);
        const float radius    = radiusDist(rng);
        const float bobRate   = bobRateDist(rng);
        const float bobMag    = bobMagDist(rng);
        spawnOrbFancy(hexQ, hexR, character, radius, bobRate, bobMag, eyes, yawDist(rng));
        ++spawned;
    }
    std::cout << "Spawned " << spawned << " orb fancies" << std::endl;
}

void Orbs::dropOrbs(int count)
{
    constexpr float DISTANCE = 15.0f; // Metres in front of the player
    constexpr float SPREAD   = 5.0f;

    static std::mt19937 rng(2024);
    std::uniform_real_distribution<float> offset(-SPREAD, SPREAD), radiusDist(0.2f, 1.2f);
    std::uniform_real_distribution<float> yaw(0.0f, 360.0f), gaze(-0.7f, 0.7f);
    std::uniform_int_distribution<int>    species(0, SPECIES_COUNT - 1);

    const auto& player = m_entityManager.getTransform(m_player);
    const glm::vec3 forward = player.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec2 ahead   = glm::normalize(glm::vec2(forward.x, forward.z)) * DISTANCE;

    for (int i = 0; i < count; ++i)
    {
        const float x = player.pos.x + ahead.x + offset(rng);
        const float z = player.pos.z + ahead.y + offset(rng);
        CTransform3D t(sf::Vector3f(x, m_land.heightAt(x, z) + 5.0f + i * 0.15f, z));
        t.setRotation(0.0f, yaw(rng), 0.0f);

        const COrb orb(radiusDist(rng));
        CEyes eyes;
        eyes.gazeDirection = { gaze(rng), gaze(rng) };
        const int look = species(rng);

        m_entityManager.queueSpawn("orb", [=](SoAEntityHandle e, EntityManager& em)
        {
            em.addTransform(e, t);
            em.addOrb(e, orb);
            em.addBob(e, CBob(0.5f, 0.1f, 0.0f));
            em.addEyes(e, eyes);
            em.getOrb(e).speciesIdx = look;
        });
    }
}
