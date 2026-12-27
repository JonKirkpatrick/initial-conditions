#include "environment/EyeReactions.h"
#include "ecs/ComponentTypes.hpp"
#include "environment/EyeBehaviour.h"
#include "environment/OrbPhysics.h"

#include <algorithm>

namespace {

constexpr float NOTICE_DISTANCE = 14.0f; // Metres at which it sees the player
constexpr float WARY            = 0.3f;  // Annoyance above which it does not trust the player
constexpr float FED_UP          = 2.5f;  // Annoyance above which it is angry rather than scared

} // namespace

float EyeReactions::random(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_rng);
}

void EyeReactions::feel(CEyes& eyes, EyeMood feeling, float seconds, std::optional<glm::vec3> from)
{
    eyes.feeling     = feeling;
    eyes.feelingTime = seconds;
    eyes.feelingFrom = from;
}

/// Surprised by something landing next to it, if it was resting.
void EyeReactions::noticeLandings(CEyes& eyes, const OrbBody& body, const World& world)
{
    constexpr float NEARBY     = 2.5f;  // Metres between the two
    constexpr float USED_TO_IT = 25.0f; // Seconds before it can be surprised again

    if (!body.asleep || eyes.feelingTime > 0.0f || eyes.sinceSurprise < USED_TO_IT) return;
    for (const Landing& landing : world.landings)
    {
        const glm::dvec3 offset = landing.position - body.position;
        const double     reach  = NEARBY + landing.radius + body.radius;
        if (glm::dot(offset, offset) > reach * reach) continue;

        eyes.sinceSurprise = 0.0f;
        feel(eyes, EyeMood::Surprised, random(1.5f, 3.0f), glm::vec3(landing.position));
        return;
    }
}

/// Fear at first, but anger if the player will not stop.
void EyeReactions::takeOffence(CEyes& eyes, OrbBody& body, float dt)
{
    constexpr float FORGIVING = 1.0f / 20.0f; // Per second
    constexpr float NEW_SHOVE = 0.6f;         // Seconds without one before it counts as another
    constexpr float LEANING   = 0.4f;         // Per second that the player keeps pushing
    constexpr float MOST      = 5.0f;

    eyes.sinceShove += dt;
    eyes.annoyance   = std::max(eyes.annoyance - FORGIVING * dt, 0.0f);
    if (!body.startled) return;

    body.startled = false;
    if (!body.shoved)
    {
        feel(eyes, EyeMood::Scared, random(2.0f, 4.0f), glm::vec3(body.startledFrom));
        return;
    }
    eyes.annoyance  = std::min(eyes.annoyance + (eyes.sinceShove > NEW_SHOVE ? 1.0f : LEANING * dt), MOST);
    eyes.sinceShove = 0.0f;
    if (eyes.annoyance > FED_UP) feel(eyes, EyeMood::Angry, random(4.0f, 7.0f));
    else                         feel(eyes, EyeMood::Scared, random(2.0f, 4.0f));
}

/// Pleased to reach the player who called it, and sorry to see them go.
void EyeReactions::meetPlayer(CEyes& eyes, COrb& orb, float distance, float dt)
{
    constexpr float TOGETHER = 12.0f; // Metres
    constexpr float APART    = 18.0f;

    eyes.fondness = std::max(eyes.fondness - dt, 0.0f);
    if (orb.trip.mood != OrbMood::Resting || eyes.feelingTime > 0.0f) return;

    if (orb.trip.called)
    {
        orb.trip.called = false;
        eyes.fondness   = 60.0f;
        if (distance < TOGETHER) feel(eyes, EyeMood::Happy, random(6.0f, 10.0f));
    }
    if (eyes.fondness > 0.0f && distance > APART)
    {
        eyes.fondness = 0.0f;
        feel(eyes, EyeMood::Sad, random(5.0f, 9.0f));
    }
}

void EyeReactions::update(CEyes& eyes, COrb& orb, OrbBody& body, const World& world, float dt)
{
    constexpr float FURTHEST_SIDE = 0.1f; // Cosine of the widest angle it sees the player at, about 84 degrees
    const glm::vec3 toPlayer = world.playerFace - glm::vec3(body.position);
    const float     distance = glm::length(toPlayer);
    const glm::vec3 forward  = body.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    const bool      inSight  = distance < NOTICE_DISTANCE && glm::dot(forward, toPlayer) > FURTHEST_SIDE * distance;

    if (eyes.bedtime < 0.0f) eyes.bedtime = random(0.05f, 0.4f);
    eyes.sinceSurprise += dt;
    noticeLandings(eyes, body, world);
    takeOffence(eyes, body, dt);
    meetPlayer(eyes, orb, distance, dt);

    // It does not get over anything while flying through the air
    const bool helpless = !body.supported && !body.holdsAttitude && !body.asleep && orb.trip.mood != OrbMood::Swimming;
    if (eyes.feelingTime > 0.0f && !helpless) eyes.feelingTime -= dt;

    EyeMood mood = EyeMood::Calm;
    std::optional<glm::vec3> target;

    if (eyes.feelingTime > 0.0f)
    {
        mood   = eyes.feeling;
        target = eyes.feelingFrom.value_or(world.playerFace);
    }
    else if (orb.trip.mood != OrbMood::Resting)
    {
        if (orb.trip.called) mood = EyeMood::Happy;
        if (orb.trip.mood != OrbMood::Rolling) target = orb.trip.aim;
    }
    else
    {
        // Someone who just stands there, or was rude before, needs watching. Until that gets boring
        constexpr float CLOSE = 6.0f, ODD = 5.0f, BORING = 20.0f; // Metres, seconds, seconds
        const bool staring = inSight && distance < CLOSE + body.radius && !world.playerWalks;
        eyes.staredAt = staring ? eyes.staredAt + dt : 0.0f;
        const bool odd  = eyes.staredAt > ODD && eyes.staredAt < BORING && eyes.fondness <= 0.0f;
        const bool wary = inSight && eyes.annoyance > WARY;

        if (glances(eyes, inSight, world, dt) || odd || wary) target = world.playerFace;
        if (odd || wary)                                      mood = EyeMood::Suspicious;
        else if (world.daylight < eyes.bedtime && body.asleep) mood = EyeMood::Sleepy;
    }

    // Looking at anything while tumbling would only make the eyes spin the other way
    constexpr float DIZZY = 4.0f; // Radians per second
    EyeBehaviour::setMood(eyes, mood);
    if (target && glm::length(body.spin) < DIZZY) EyeBehaviour::lookAt(eyes, *target);
    else                                          EyeBehaviour::lookAhead(eyes);
}

/// Whether it is looking at the player just now. It does so for a moment, and then again later.
bool EyeReactions::glances(CEyes& eyes, bool inSight, const World& world, float dt)
{
    if (!inSight)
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
