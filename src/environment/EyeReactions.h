/**
 * @file EyeReactions.h
 * @brief Decides what orbs look at, and in what mood, from what happens to them.
 */

#pragma once
#include <optional>
#include <random>
#include <vector>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct CEyes;
struct COrb;
struct OrbBody;
enum class EyeMood;

/**
 * @brief Feelings come first, then the way ahead, then the player passing by.
 *
 * EyeBehaviour moves the eyes accordingly.
 */
class EyeReactions
{
public:
    /// Something that just came down hard.
    struct Landing
    {
        glm::dvec3 position;
        float      radius;
    };

    struct World
    {
        glm::vec3 playerFace;
        bool      playerWalks;
        float     daylight; ///< 0 at night, 1 in full daylight.
        std::vector<Landing> landings; ///< During this frame.
    };

    /// Also takes note of whatever startled the orb, so that it counts only once.
    void update(CEyes& eyes, COrb& orb, OrbBody& body, const World& world, float dt);

private:
    /// Without a place, it is about the player, wherever they go.
    static void feel(CEyes& eyes, EyeMood feeling, float seconds, std::optional<glm::vec3> from = std::nullopt);

    void noticeLandings(CEyes& eyes, const OrbBody& body, const World& world);
    void takeOffence(CEyes& eyes, OrbBody& body, float dt);
    void meetPlayer(CEyes& eyes, COrb& orb, float distance, float dt);
    bool glances(CEyes& eyes, bool inSight, const World& world, float dt);
    float random(float low, float high);

    std::mt19937 m_rng{ 55 };
};
