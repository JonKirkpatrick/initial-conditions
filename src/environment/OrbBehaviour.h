/**
 * @file OrbBehaviour.h
 * @brief What orbs decide to do. OrbPhysics works out what then happens.
 */

#pragma once
#include "environment/OrbPhysics.h"
#include <random>

struct COrb;

class OrbBehaviour {
public:
    /// Lets one orb of the simulation decide what to do next.
    void update(OrbPhysics& physics, int index, COrb& orb, float dt);

private:
    /// Gets an orb that came to rest at an angle back on its feet.
    void rightItself(OrbPhysics& physics, int index, COrb& orb, float dt);

    std::mt19937 m_rng{ 7 };
};
