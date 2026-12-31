#include "scenes/Orbs.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "core/WorldCoordinates.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"

#include <SFML/System/Clock.hpp>
#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <random>
#include <set>
#include <unordered_set>
#include <utility>

namespace WCH = WorldCoordinates::Hex;

Orbs::Orbs(EntityManager& entities, const Land& land, CollisionWorld& collision, const SoAEntityHandle& player,
           const std::string& movementPath, std::function<bool(SoAEntityHandle)> isDirected)
    : m_entityManager(entities), m_land(land), m_collision(collision), m_player(player), m_isDirected(std::move(isDirected))
    , m_orbMovementPath(movementPath)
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
    const float        groundY  = m_land.groundAt(groundXZ.x, groundXZ.y);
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

        if (height <= m_land.stillWaterAt(worldPos.x, worldPos.y) + 1.5f) {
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
    CTransform3D t(sf::Vector3f(groundXZ.x, m_land.groundAt(groundXZ.x, groundXZ.y) + radius + hover, groundXZ.y));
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
        if (m_land.heightAt(worldPos.x, worldPos.y) <= m_land.stillWaterAt(worldPos.x, worldPos.y) + 1.5f) continue;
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

void Orbs::removeCharacter(SoAEntityHandle character)
{
    const int body = m_entityManager.getOrb(character).body;
    if (body >= 0) removeOrbBody(body);
    m_entityManager.destroyEntity(character);
}

std::array<std::vector<SoAEntityHandle>, 2> Orbs::bobAndJoin(float dt, const std::optional<SoAEntityHandle>& rider)
{
    const sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    std::array<std::vector<SoAEntityHandle>, 2> nearby; // Creatures, then fancies
    for (const bool fancy : { false, true })
    {
        // Further than the player can sprint in the longest frame plus the reach of the largest orb
        constexpr float NEARBY = 8.0f;
        std::vector<int> close, joining;

        const auto& orbEntities = m_entityManager.getEntities(fancy ? "orbFancy" : "orb");
        const int numOrbs = static_cast<int>(orbEntities.size());

        #pragma omp parallel for schedule(static)
        for (int i = 0; i < numOrbs; ++i)
        {
            auto orb = orbEntities[i];
            if (!m_entityManager.hasTransform(orb)) continue;

            auto& t = m_entityManager.getTransform(orb);
            const COrb& shape = m_entityManager.getOrb(orb);

            const float dx = t.pos.x - playerPos.x, dz = t.pos.z - playerPos.z;
            const float distanceSquared = dx * dx + dz * dz;
            if (rider && orb == *rider) continue; // Goes where the walker goes
            const bool  joins = shape.body < 0 && distanceSquared < ORB_PHYSICS_RANGE * ORB_PHYSICS_RANGE
                // Without its terrain, an orb would fall to height 0
                && m_land.isLoaded(t.pos.x, t.pos.z);
            if (joins)
            {
                #pragma omp critical
                joining.push_back(i);
            }
            if (distanceSquared < NEARBY * NEARBY)
            {
                #pragma omp critical
                close.push_back(i);
            }

            if (shape.body < 0 && !joins)
            {
                t.pos += t.velocity * dt;
                updateOrbBobbing(orb, dt);
            }
        }

        // Threads add them in any order
        std::sort(joining.begin(), joining.end());
        std::sort(close.begin(), close.end());
        for (const int i : joining) startOrbPhysics(orbEntities[i], fancy);
        for (const int i : close)   nearby[fancy].push_back(orbEntities[i]);
    }
    return nearby;
}

void Orbs::updateOrbBobbing(SoAEntityHandle e, float dt)
{
    const std::string& tag = m_entityManager.getTag(e);
    if (tag != "orb" && tag != "orbFancy") return;

    auto& t   = m_entityManager.getTransform(e);
    auto& bob = m_entityManager.getBob(e);
    auto& orb = m_entityManager.getOrb(e);

    bob.accumulator = std::fmod(bob.accumulator + bob.rate * dt, 1.0f);

    const float bobbing = std::sin(bob.accumulator * 6.2831853f);
    const float bobbed  = m_land.floorAt(t.pos.x, t.pos.y, t.pos.z) + bob.magnitude * (1.0f + bobbing) + orb.radius + orb.hover;

    // Afloat, a bit over a third of it is under water
    const float afloat = m_land.stillWaterAt(t.pos.x, t.pos.z) + orb.radius * (0.2f + 0.15f * bobbing);

    t.pos.y      = std::max(bobbed, afloat);
    t.velocity.y = 0.0f;
}

void Orbs::startOrbPhysics(SoAEntityHandle e, bool fancy)
{
    auto& t   = m_entityManager.getTransform(e);
    auto& orb = m_entityManager.getOrb(e);

    OrbBody body;
    body.owner    = e;
    body.position = { t.pos.x, t.pos.y, t.pos.z };
    body.velocity = toGLMVec3(t.velocity);
    body.orientation = t.orientation();
    body.parts    = fancy ? &m_orbFancyParts[orb.speciesIdx] : &m_orbParts;
    t.velocity    = { 0.0f, 0.0f, 0.0f }; // The physics keeps its own from here on

    // Caps and hair stick out past the body. Wings are left out, or flyers would be far too wide
    const bool  flies    = fancy && m_orbFancyMovements[orb.speciesIdx].flight != OrbFlight::None;
    const float sideways = fancy && !flies
        ? Assets::Instance().getOrbFancyShape(orb.speciesIdx).boundsHalfSize.y : 1.0f;
    body.radius       = orb.radius * std::max(sideways, 1.0f);
    body.groundRadius = orb.radius;
    // Just outside addOrbCollider()'s sphere. Flyers are slim, so only their true shape counts
    body.playerRadius = flies ? 0.0f : std::max(body.radius, orb.radius * 1.15f);
    body.inverseMass  = 1.0f / (orb.radius * orb.radius); // True weights differ so much that piles get crushed

    if (m_isDirected(e))
    {
        // A plain ball, or its hair would make it stumble while rolling. Heavy enough to nudge others
        constexpr float WEIGHT = 3.0f; // Times that of other orbs its size
        body.parts        = nullptr;
        body.radius       = orb.radius;
        body.inverseMass /= WEIGHT;
    }

    orb.body = m_orbPhysics.add(body);

    if (flies)
    {
        // It was hovering, so let it come down where it is
        orb.trip = OrbTrip{};
        orb.trip.mood = OrbMood::Landing;
        orb.trip.goal = { t.pos.x, t.pos.z };
        m_orbPhysics.holdAttitude(orb.body, t.orientation(), true);
    }
}

void Orbs::removeOrbBody(int index)
{
    const std::vector<OrbBody>& bodies = m_orbPhysics.bodies();
    const auto tell = [&](int body) // Its owner, if that still exists
    {
        const SoAEntityHandle owner = bodies[index].owner;
        if (m_entityManager.hasOrb(owner)) m_entityManager.getOrb(owner).body = body;
    };

    tell(-1);
    m_orbPhysics.remove(index);
    if (index < static_cast<int>(bodies.size())) tell(index);
}

void Orbs::updateOrbPhysics(float dt, const OrbPhysics::Player& walker)
{
    const sf::Clock clock;
    const auto& player = m_entityManager.getTransform(m_player);
    std::vector<OrbBody>& bodies = m_orbPhysics.bodies();

    // Orbs are let go a little further out than they join, so none keeps switching at the edge
    constexpr double LEAVE_RANGE = ORB_PHYSICS_RANGE * 1.1;
    for (int i = static_cast<int>(bodies.size()) - 1; i >= 0; --i)
    {
        if (m_isDirected(bodies[i].owner)) continue; // The player is wherever it is
        const bool exists = m_entityManager.hasOrb(bodies[i].owner); // The debug overlay can destroy orbs
        const glm::dvec2 offset(bodies[i].position.x - player.pos.x, bodies[i].position.z - player.pos.z);
        if (exists && glm::dot(offset, offset) < LEAVE_RANGE * LEAVE_RANGE) continue;

        removeOrbBody(i);
    }

    const OrbPhysics::GroundQuery ground = [this](float x, float z) -> OrbPhysics::Ground
    {
        return { m_land.heightAt(x, z), toGLMVec3(m_land.normalAt(x, z)) };
    };
    m_orbPhysics.platform = [this](const glm::vec3& centre) -> std::optional<OrbPhysics::Ground>
    {
        const auto deck = m_land.deckBelow(centre);
        if (!deck) return std::nullopt;
        return OrbPhysics::Ground{ deck->height, deck->normal };
    };
    // An orb on a bridge plans its way along it
    float from = 0.0f;
    const OrbPhysics::GroundQuery floor = [&](float x, float z) -> OrbPhysics::Ground
    {
        return { m_land.floorAt(x, from, z), m_land.floorNormalAt(x, from, z) };
    };
    const OrbPhysics::Water water{
        .at = [this](float x, float z) { return m_land.seaAt(x, z); },
        .highest = m_land.highestSea(),
        .stillAt = [this](float x, float z) { return m_land.stillWaterAt(x, z); } };
    const OrbBehaviour::World world{ floor, m_land.seaLevel(), m_collision, water, water.stillAt };
    for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
    {
        if (m_isDirected(bodies[i].owner)) continue; // Does as it is told
        from = static_cast<float>(bodies[i].position.y);
        COrb& orb = m_entityManager.getOrb(bodies[i].owner);
        const auto& movements = bodies[i].parts == &m_orbParts ? m_orbMovements : m_orbFancyMovements;
        m_orbBehaviour.update(m_orbPhysics, i, orb, movements[orb.speciesIdx], world, dt);
    }

    m_orbPhysics.update(dt, ground, m_collision, walker, &water);

    for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
    {
        const glm::dvec3 p = m_orbPhysics.drawPosition(i);
        auto& t = m_entityManager.getTransform(bodies[i].owner);
        t.pos = sf::Vector3f(float(p.x), float(p.y), float(p.z));

        // Only orbs that turned need their directions worked out again
        const glm::quat turned = m_orbPhysics.drawOrientation(i);
        if (turned != t.orientation()) t.setOrientation(turned);
    }

    m_orbPhysicsMs = std::lerp(m_orbPhysicsMs, clock.getElapsedTime().asMicroseconds() / 1000.0f, 0.05f);
}

void Orbs::addOrbCollider(SoAEntityHandle e, bool fancy)
{
    const auto& t   = m_entityManager.getTransform(e);
    const auto& orb = m_entityManager.getOrb(e);
    const glm::vec3 centre = toGLMVec3(t.pos);

    if (!fancy)
    {
        // Reaches the front of the eyes, as placed in orbCompound.glsl
        constexpr float WITH_EYES = 1.144f;
        m_collision.addMover({ centre, glm::mat3(orb.radius * WITH_EYES) });
        return;
    }

    const glm::mat3 toWorld = glm::mat3_cast(t.orientation()) * orb.radius;
    for (const OrbPart& part : m_orbFancyParts[orb.speciesIdx])
        m_collision.addMover({ centre + toWorld * part.centre, toWorld * part.semiAxes });
}

void Orbs::callOrbs(float distance)
{
    const sf::Vector3f& pos = m_entityManager.getTransform(m_player).pos;
    for (int i = 0; i < static_cast<int>(m_orbPhysics.bodies().size()); ++i)
    {
        const OrbBody& body = m_orbPhysics.bodies()[i];
        if (glm::distance(body.position, glm::dvec3(pos.x, pos.y, pos.z)) > distance) continue;

        constexpr float ROOM = 2.5f; // Metres to leave around the player
        COrb& orb = m_entityManager.getOrb(body.owner);
        const bool flies = body.parts != &m_orbParts && m_orbFancyMovements[orb.speciesIdx].flight != OrbFlight::None;
        if (flies)
        {
            // Beside the player rather than on top, on the side it comes from
            const glm::vec2 from = Heading::flat(body.position) - glm::vec2(pos.x, pos.z);
            const float     away = std::max(glm::length(from), 0.1f);
            OrbBehaviour::setFlightGoal(m_orbPhysics, i, orb, glm::vec2(pos.x, pos.z) + from / away * (ROOM * 2.0f));
        }
        else OrbBehaviour::setGoal(orb, { pos.x, pos.z }, ROOM + body.radius);
        orb.trip.called = true;
    }
}

void Orbs::updateOrbEyes(float dt, const EyesView& view)
{
    constexpr float WATCH_DISTANCE = 100.0f;
    constexpr float EYES_DISTANCE  = 300.0f; // Even the largest eyes are only a pixel or two from here
    static_assert(EYES_DISTANCE < ORB_PHYSICS_RANGE);

    if (m_orbsWatchPlayer)
    {
        const glm::vec3 face = view.playerFace;
        forEachEyesWithin(WATCH_DISTANCE, [&](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAt(eyes, face); });
    }

    EyeReactions::World world{
        .playerFace  = view.playerFace,
        .playerWalks = view.playerWalks,
        .daylight    = view.daylight,
        .landings    = {} };

    for (const OrbPhysics::Landing& landing : m_orbPhysics.landings())
    {
        const OrbBody& body = m_orbPhysics.bodies()[landing.index];
        if (glm::distance(glm::vec3(body.position), world.playerFace) < EYES_DISTANCE)
            world.landings.push_back({ body.position, body.radius });
    }

    forEachEyesWithin(EYES_DISTANCE, [&](OrbBody& body, CEyes& eyes)
    {
        const auto& t   = m_entityManager.getTransform(body.owner);
        auto&       orb = m_entityManager.getOrb(body.owner);

        // Between the eyes. Creatures have them where orbCompound.glsl puts them
        glm::vec3 between(0.0f, 0.35f, -0.78f);
        if (body.parts != &m_orbParts)
        {
            const glm::vec4& eye = Assets::Instance().getOrbFancyShape(orb.speciesIdx).eyeCentreAndSpecies;
            between = { 0.0f, eye.z, -eye.x };
        }
        if (m_isDirected(body.owner)) view.direct(body, eyes);
        else
        {
            // They know very well who ran into them
            if (view.character && body.startled && glm::distance(body.startledFrom, *view.character) < CHARACTER_HEIGHT) body.shoved = true;
            if (m_orbsReact) m_eyeReactions.update(eyes, orb, body, world, dt);
            OrbBehaviour::followEyes(orb, body, eyes, dt);
        }
        if (const auto face = orb.isFigure ? view.face(body.owner) : std::nullopt)
        {
            m_eyeBehaviour.update(eyes, face->position, face->rotation, view.daylight, dt);
            return;
        }
        const glm::quat orientation = t.orientation();
        m_eyeBehaviour.update(eyes, toGLMVec3(t.pos) + orientation * between * orb.radius, orientation, view.daylight, dt);
    });

    // What nobody reacted to by now is old news
    for (OrbBody& body : m_orbPhysics.bodies()) body.startled = false;
}
