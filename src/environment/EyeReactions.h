/**
 * @file EyeReactions.h
 * @brief Decides what orbs look at, and in what mood, from what happens to them.
 */

#pragma once
#include <random>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct CEyes;
struct COrb;
struct OrbBody;

/**
 * @brief The most urgent thing wins: a fright, then the way ahead, then the player passing by.
 *
 * EyeBehaviour moves the eyes accordingly.
 */
class EyeReactions
{
public:
    struct World
    {
        glm::vec3 playerFace;
        bool      playerWalks;
        float     daylight; ///< 0 at night, 1 in full daylight.
    };

    /// Also takes note of whatever startled the orb, so that it counts only once.
    void update(CEyes& eyes, const COrb& orb, OrbBody& body, const World& world, float dt);

private:
    bool glances(CEyes& eyes, const OrbBody& body, const World& world, float dt);
    float random(float low, float high);

    std::mt19937 m_rng{ 55 };
};
