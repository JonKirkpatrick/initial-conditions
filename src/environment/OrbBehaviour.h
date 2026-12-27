/**
 * @file OrbBehaviour.h
 * @brief What orbs decide to do. OrbPhysics works out what then happens.
 */

#pragma once
#include "environment/OrbPhysics.h"
#include <random>

struct COrb;
struct OrbMovement;

class OrbBehaviour {
public:
    /// What orbs know about their surroundings.
    struct World {
        const OrbPhysics::GroundQuery& ground;
        float seaLevel;
    };

    /// Lets one orb of the simulation decide what to do next.
    void update(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);

    /// Sends an orb somewhere. It has arrived once within the given distance.
    static void setGoal(COrb& orb, glm::vec2 goal, float arrivalDistance);

private:
    /// Gets an orb that came to rest at an angle back on its feet.
    void rightItself(OrbPhysics& physics, int index, COrb& orb, float dt);

    void rest(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);
    void bounce(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);
    void roll(OrbPhysics& physics, int index, COrb& orb, const World& world, float dt);

    void wander(const OrbBody& body, COrb& orb, const OrbMovement& movement, const World& world);
    void stop(COrb& orb, const OrbMovement& movement);
    float random(float low, float high);

    std::mt19937 m_rng{ 7 };
};
