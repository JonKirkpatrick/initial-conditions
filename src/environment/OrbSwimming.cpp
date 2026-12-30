#include "ecs/ComponentTypes.hpp"
#include "environment/Heading.h"
#include "environment/OrbBehaviour.h"
#include "environment/OrbMovement.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <optional>

using namespace Heading;

namespace {

constexpr float CLIMBABLE = 0.75f;  // Height of the ground's normal, about 41 degrees
constexpr float LEVEL     = 0.99f;  // About 8 degrees. An orb that gets bumped there does not roll back into the sea

/// The nearest place this far above the sea, on ground no steeper than given.
std::optional<glm::vec2> nearestShore(glm::vec2 from, const OrbBehaviour::World& world,
                                      float above, float steepest, float furthest)
{
    constexpr int WAYS = 32;

    for (float distance = 2.0f; distance < furthest; distance = distance * 1.08f + 1.0f)
    {
        for (int i = 0; i < WAYS; ++i)
        {
            const float     angle = glm::two_pi<float>() * i / WAYS;
            const glm::vec2 place = from + glm::vec2(std::cos(angle), std::sin(angle)) * distance;
            const OrbPhysics::Ground there = world.ground(place.x, place.y);
            if (there.height > std::max(world.waterAt(place), world.waterAt(from)) + above && there.normal.y > steepest) return place;
        }
    }
    return std::nullopt;
}

} // namespace

void OrbBehaviour::fallIn(OrbPhysics& physics, int index, COrb& orb)
{
    const bool      called = orb.trip.called;
    const bool      ashore = orb.trip.ashore;
    const glm::vec2 goal   = orb.trip.goal;

    orb.trip = OrbTrip{};
    orb.trip.mood     = OrbMood::Swimming;
    orb.trip.restTime = random(3.0f, 9.0f); // Drifts for a while first
    if (called || ashore)
    {
        orb.trip.called     = called;
        orb.trip.goal       = goal;
        orb.trip.knowsShore = true;
        orb.trip.restTime   = 0.5f;
    }
    orb.getUpDelay = -1.0f;
    orb.turning    = false;
    physics.releaseAttitude(index);
}

bool OrbBehaviour::goAshore(const OrbBody& body, COrb& orb, const World& world)
{
    const bool called = orb.trip.called;
    const float above = random(1.5f, 4.0f); // Metres. Leaves room for whoever comes next
    std::optional<glm::vec2> shore;
    if (called && orb.trip.knowsShore) shore = orb.trip.goal;
    if (!shore) shore = nearestShore(flat(body.position), world, above, LEVEL, 60.0f);
    if (!shore) shore = nearestShore(flat(body.position), world, above, CLIMBABLE, 60.0f);
    if (!shore) return false;
    setGoal(orb, *shore, 0.5f + body.groundRadius);
    orb.trip.called = called;
    orb.trip.ashore = true;
    return true;
}

void OrbBehaviour::swim(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                        const World& world, float dt)
{
    const OrbBody&  body = physics.bodies()[index];
    OrbTrip&        trip = orb.trip;
    const glm::vec2 here = flat(body.position);
    const float     size = std::sqrt(body.groundRadius);

    // 1. Where it touches the ground: carry on in bounces to somewhere dry
    constexpr float STANDING = 0.25f; // Seconds
    const float gap    = static_cast<float>(body.position.y) - body.groundRadius - world.ground(here.x, here.y).height;
    const bool  stands = body.supported && gap < 0.1f * body.groundRadius + 0.05f;
    trip.wetTime = std::max(trip.wetTime + (stands ? dt : -0.5f * dt), 0.0f); // Waves keep lifting it
    if (trip.wetTime > STANDING)
    {
        physics.releaseAttitude(index);
        if (movement.flight != OrbFlight::None) takeOff(physics, index, orb, movement, world);
        else if (!goAshore(body, orb, world)) stop(orb, movement);
        return;
    }

    // 2. Drift
    trip.restTime -= dt;
    if (trip.restTime > 0.0f) return;
    if (movement.flight != OrbFlight::None)
    {
        takeOff(physics, index, orb, movement, world);
        return;
    }
    if (!trip.knowsShore)
    {
        const std::optional<glm::vec2> shore = nearestShore(here, world, 1.0f, CLIMBABLE, 500.0f);
        if (!shore)
        {
            trip.restTime = random(5.0f, 10.0f); // Far out at sea; maybe the wind helps
            return;
        }
        trip.goal       = *shore;
        trip.knowsShore = true;
        trip.closest    = glm::distance(here, *shore);
    }

    // 3. Paddle there. If that gets it nowhere, have a rest and look for another way
    const glm::vec2 toGoal   = trip.goal - here;
    const float     distance = glm::length(toGoal);
    trip.stuckTime += dt;
    if (distance < trip.closest - 0.3f)
    {
        trip.closest   = distance;
        trip.stuckTime = 0.0f;
    }
    constexpr float GIVE_UP_TIME = 15.0f;
    if (trip.stuckTime > GIVE_UP_TIME || distance < 0.5f)
    {
        trip.stuckTime  = 0.0f;
        trip.knowsShore = trip.called = false;
        trip.aim.reset();
        trip.restTime   = random(2.0f, 5.0f);
        physics.releaseAttitude(index);
        return;
    }
    trip.aim = glm::vec3(trip.goal.x, world.ground(trip.goal.x, trip.goal.y).height, trip.goal.y);

    // Turns, then pushes along in strokes, rocking from side to side
    const glm::vec2 direction = toGoal / distance;
    const glm::vec2 facingNow = of(body.holdsAttitude ? body.attitude : body.orientation);
    const float     most      = 1.8f / size * dt; // Radians
    const glm::vec2 heading   = rotated(facingNow, glm::clamp(angleTo(facingNow, direction), -most, most));

    trip.legTime += dt * movement.rate / size;
    const float stroke = std::sin(trip.legTime * glm::two_pi<float>());

    constexpr float LEAN = 0.6f, ROCKING = glm::radians(7.0f), STRENGTH = 4.5f;
    const glm::vec3 up     = glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 normal = world.water.at(here.x, here.y).normal;
    const glm::vec3 lean   = glm::normalize(glm::mix(up, normal, LEAN));
    const glm::quat tilt   = glm::normalize(glm::quat(1.0f + glm::dot(up, lean), glm::cross(up, lean)));
    const glm::quat rock   = glm::angleAxis(stroke * ROCKING, glm::vec3(0.0f, 0.0f, 1.0f));
    physics.holdAttitude(index, tilt * facing(heading) * rock);

    const float ahead = std::max(glm::dot(heading, direction), 0.0f);
    // The wind holds small ones back most, so they try harder
    const float push  = body.submerged > 0.0f ? STRENGTH * std::max(size, 1.1f) * stroke * stroke * ahead : 0.0f;
    physics.setEffort(index, glm::vec3(heading.x, 0.0f, heading.y) * push);
}
