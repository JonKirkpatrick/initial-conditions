/**
 * @file OrbBehaviour.h
 * @brief What orbs decide to do. OrbPhysics works out what then happens.
 */

#pragma once
#include "environment/OrbPhysics.h"
#include <random>

class CollisionWorld;
struct CEyes;
struct COrb;
struct OrbMovement;

class OrbBehaviour {
public:
    /// What orbs know about their surroundings.
    struct World {
        const OrbPhysics::GroundQuery& ground;
        float seaLevel;
        const CollisionWorld& props;
        const OrbPhysics::Water& water;
        std::function<float(float x, float z)> stillWater{}; ///< Height without waves, where there are lakes and rivers.

        float waterAt(glm::vec2 place) const { return stillWater ? stillWater(place.x, place.y) : seaLevel; }
    };

    /// Lets one orb of the simulation decide what to do next.
    void update(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);

    /// Sends an orb somewhere. It has arrived once within the given distance.
    static void setGoal(COrb& orb, glm::vec2 goal, float arrivalDistance);

    /// The same for one that flies. It lands there.
    static void setFlightGoal(OrbPhysics& physics, int index, COrb& orb, glm::vec2 goal);

    /// Has a resting orb turn round to what it looks at, once that is too far to the side for its eyes.
    static void followEyes(COrb& orb, const OrbBody& body, CEyes& eyes, float dt);

private:
    /// Gets an orb that came to rest at an angle back on its feet.
    void rightItself(OrbPhysics& physics, int index, COrb& orb, float dt);

    void turnRound(OrbPhysics& physics, int index, COrb& orb, float dt);
    void rest(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);
    void bounce(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);
    void roll(OrbPhysics& physics, int index, COrb& orb, const World& world, float dt);

    // In OrbSwimming.cpp
    void fallIn(OrbPhysics& physics, int index, COrb& orb);
    bool goAshore(const OrbBody& body, COrb& orb, const World& world);
    void swim(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);

    void wander(const OrbBody& body, COrb& orb, const OrbMovement& movement, const World& world);
    void stop(COrb& orb, const OrbMovement& movement);

    // In OrbFlight.cpp
    static bool isLandingPlace(glm::vec2 place, float radius, const World& world);
    void chooseLeg(const OrbBody& body, COrb& orb, const OrbMovement& movement, const World& world);
    void takeOff(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world);
    static void spring(OrbPhysics& physics, int index);
    void land(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement);
    void fly(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);
    void glide(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world);
    void hover(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world, float dt);

    float random(float low, float high);

    std::mt19937 m_rng{ 7 };
};
