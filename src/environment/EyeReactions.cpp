#include "environment/EyeReactions.h"
#include "ecs/ComponentTypes.hpp"
#include "environment/EyeBehaviour.h"
#include "environment/OrbPhysics.h"

#include <algorithm>

float EyeReactions::random(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_rng);
}

void EyeReactions::update(CEyes& eyes, const COrb& orb, OrbBody& body, const World& world, float dt)
{
    if (eyes.bedtime < 0.0f) eyes.bedtime = random(0.05f, 0.4f);

    if (body.startled)
    {
        body.startled   = false;
        eyes.frightTime = random(2.0f, 4.0f);
        eyes.frightFrom = glm::vec3(body.startledFrom);
    }

    // It does not get over it while still flying through the air
    const bool helpless = !body.supported && !body.holdsAttitude && !body.asleep;
    if (eyes.frightTime > 0.0f && !helpless) eyes.frightTime -= dt;

    // Looking at anything while tumbling would only make the eyes spin the other way
    constexpr float DIZZY = 4.0f; // Radians per second
    const bool steady = glm::length(body.spin) < DIZZY;

    const bool resting = orb.trip.mood == OrbMood::Resting;
    EyeMood mood = EyeMood::Calm;
    std::optional<glm::vec3> target;

    if (eyes.frightTime > 0.0f)
    {
        mood   = EyeMood::Scared;
        target = eyes.frightFrom;
    }
    else if (!resting)
    {
        if (orb.trip.mood != OrbMood::Rolling) target = orb.trip.aim;
    }
    else
    {
        if (world.daylight < eyes.bedtime && body.asleep) mood = EyeMood::Sleepy;
        if (glances(eyes, body, world, dt)) target = world.playerFace;
    }

    EyeBehaviour::setMood(eyes, mood);
    if (target && steady) EyeBehaviour::lookAt(eyes, *target);
    else                  EyeBehaviour::lookAhead(eyes);
}

/// Whether it is looking at the player just now. It does so for a moment, and then again later.
bool EyeReactions::glances(CEyes& eyes, const OrbBody& body, const World& world, float dt)
{
    constexpr float NOTICE_DISTANCE = 14.0f; // Metres
    constexpr float FURTHEST_SIDE   = 0.1f;  // Cosine of the widest angle it sees the player at, about 84 degrees

    const glm::vec3 toPlayer = world.playerFace - glm::vec3(body.position);
    const float     distance = glm::length(toPlayer);
    const glm::vec3 forward  = body.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    if (distance > NOTICE_DISTANCE || glm::dot(forward, toPlayer) < FURTHEST_SIDE * distance)
    {
        // Each takes a different time to notice when the player comes back
        eyes.glanceTime = 0.0f;
        eyes.glanceWait = std::min(eyes.glanceWait, random(0.1f, 1.2f));
        return false;
    }

    if (eyes.glanceTime > 0.0f)
    {
        eyes.glanceTime -= dt;
        if (eyes.glanceTime <= 0.0f) eyes.glanceWait = random(3.0f, 9.0f);
        return true;
    }

    // Someone standing still is not that interesting
    eyes.glanceWait -= world.playerWalks ? dt : 0.3f * dt;
    if (eyes.glanceWait <= 0.0f) eyes.glanceTime = random(1.5f, 4.0f);
    return eyes.glanceTime > 0.0f;
}
