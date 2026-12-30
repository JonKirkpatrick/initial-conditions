#include "environment/OrbBehaviour.h"
#include "ecs/ComponentTypes.hpp"
#include "environment/Heading.h"
#include "environment/OrbMovement.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Heading;

namespace {

constexpr float MAX_TILT      = glm::radians(10.0f); // Orbs do not mind leaning less than this
constexpr float UPRIGHT       = glm::radians(2.0f);
constexpr float HOP_TILT      = glm::radians(35.0f); // Past this, turning needs a hop
constexpr float TUMBLE_SPEED  = 1.5f;                // Metres per second at the surface; too fast to keep balance
constexpr float SETTLED_TIME  = 0.2f;                // Seconds
constexpr float STEADY_TIME   = 0.55f;               // Seconds; by then an orb that lets go falls asleep, even on a slope
constexpr float LOOSE_TIME    = 1.5f;                // Seconds an orb tumbles before it stops itself
constexpr float KNOCKED_SPEED = 4.0f;                // As TUMBLE_SPEED, but for an orb on the move
constexpr float GIVE_UP_TIME  = 10.0f;               // Seconds without getting any closer
constexpr float BRAKE_TIME    = 2.0f;                // Seconds in which a stopping orb may still spin
constexpr float SHORE         = 0.3f;                // Metres above the sea that orbs keep to

/// The shortest turn from an orientation to one with the same heading but upright.
glm::quat upright(const glm::quat& orientation)
{
    const glm::vec3 up = orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 axis = glm::cross(up, glm::vec3(0.0f, 1.0f, 0.0f));
    if (glm::length(axis) < 0.01f) axis = orientation * glm::vec3(1.0f, 0.0f, 0.0f); // Upside down: somersault
    const float tilt = std::acos(glm::clamp(up.y, -1.0f, 1.0f));
    return glm::normalize(glm::angleAxis(tilt, glm::normalize(axis)) * orientation);
}

/// Straight up, just high enough to turn over.
glm::vec3 hopToTurn(const OrbPhysics& physics, const OrbBody& body)
{
    const float height = 0.15f + 0.25f * body.groundRadius;
    return { 0.0f, std::sqrt(2.0f * physics.settings.gravity * height), 0.0f };
}

float uprightness(const OrbBody& body) { return (body.orientation * glm::vec3(0.0f, 1.0f, 0.0f)).y; }

/// Keeps track of whether an orb still gets closer to its goal. False once it should give up.
bool progresses(OrbTrip& trip, float distance, float dt)
{
    constexpr float NOTICEABLE = 0.2f;
    if (distance < trip.closest - NOTICEABLE)
    {
        trip.closest = distance;
        trip.stuckTime = 0.0f;
    }
    trip.stuckTime += dt;
    return trip.stuckTime < GIVE_UP_TIME;
}

} // namespace

float OrbBehaviour::random(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_rng);
}

void OrbBehaviour::update(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                          const World& world, float dt)
{
    orb.trip.sincePush += dt;

    const bool swims = orb.trip.mood == OrbMood::Swimming;
    const bool flies = orb.trip.mood == OrbMood::Flying || orb.trip.mood == OrbMood::Landing;
    if (!swims && !flies)
    {
        constexpr float AFLOAT = 0.25f; // Share of its volume under water
        constexpr float WET    = 0.05f;
        const float passing = orb.trip.ashore ? 1.5f : 0.3f; // Seconds. A bounce through the surf is not a swim
        const OrbBody& body = physics.bodies()[index];
        orb.trip.wetTime = body.submerged > AFLOAT && !body.supported ? orb.trip.wetTime + dt : 0.0f;
        if (orb.trip.wetTime > passing) fallIn(physics, index, orb);
        else if (orb.trip.mood == OrbMood::Resting && body.supported && body.submerged > WET
                 && movement.flight == OrbFlight::None && goAshore(body, orb, world))
            physics.releaseAttitude(index);
    }

    switch (orb.trip.mood)
    {
        case OrbMood::Resting:  rest(physics, index, orb, movement, world, dt);   break;
        case OrbMood::Bouncing: bounce(physics, index, orb, movement, world, dt); break;
        case OrbMood::Rolling:  roll(physics, index, orb, world, dt);             break;
        case OrbMood::Flying:
        case OrbMood::Landing:  fly(physics, index, orb, movement, world, dt);    break;
        case OrbMood::Swimming: swim(physics, index, orb, movement, world, dt);   break;
    }
}

void OrbBehaviour::setGoal(COrb& orb, glm::vec2 goal, float arrivalDistance)
{
    orb.trip = OrbTrip{};
    orb.trip.mood = OrbMood::Bouncing;
    orb.trip.goal = goal;
    orb.trip.arrivalDistance = arrivalDistance;
    orb.trip.sincePush = 0.0f; // Takes a look before the first bounce
}

void OrbBehaviour::stop(COrb& orb, const OrbMovement& movement)
{
    orb.trip.mood = OrbMood::Resting;
    orb.trip.restTime = movement.rest * random(0.5f, 1.5f);
}

void OrbBehaviour::rest(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                        const World& world, float dt)
{
    rightItself(physics, index, orb, dt);
    turnRound(physics, index, orb, dt);

    // Orbs new to the simulation are part way through a rest, so that they do not all leave at once
    if (orb.trip.restTime < 0.0f) orb.trip.restTime = movement.rest * random(0.0f, 1.5f);

    const OrbBody& body = physics.bodies()[index];
    const bool flies = movement.flight != OrbFlight::None;
    if (flies && !body.holdsAttitude && !body.asleep && body.supported)
    {
        // Something shoved it, so it is off
        constexpr float SHOVED = 0.5f; // Metres per second
        if (glm::length(body.velocity) > SHOVED) takeOff(physics, index, orb, movement, world);
        return;
    }

    if (!body.asleep || orb.getUpDelay >= 0.0f) return;
    orb.trip.restTime -= dt;
    if (orb.trip.restTime > 0.0f) return;
    if (flies) takeOff(physics, index, orb, movement, world);
    else       wander(body, orb, movement, world);
}

void OrbBehaviour::followEyes(COrb& orb, const OrbBody& body, CEyes& eyes, float dt)
{
    constexpr float REACH    = glm::radians(28.0f); // Just before the eyes can turn no further
    constexpr float PATIENCE = 0.4f;                // Seconds. The eyes go first

    orb.faceTowards.reset();
    if (!eyes.lookTarget || orb.trip.mood != OrbMood::Resting || eyes.mood == EyeMood::Sleepy)
    {
        eyes.strain = 0.0f;
        return;
    }

    const glm::vec2 towards = flat(*eyes.lookTarget) - flat(body.position);
    const float     angle   = std::abs(angleTo(of(body.orientation), towards));
    eyes.strain = angle > REACH ? eyes.strain + dt : 0.0f;
    if (eyes.strain > PATIENCE || orb.turning) orb.faceTowards = flat(*eyes.lookTarget);
}

void OrbBehaviour::turnRound(OrbPhysics& physics, int index, COrb& orb, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    constexpr float SHOVED = 0.3f; // Metres per second. Holding on would keep it from rolling away
    const auto letGo = [&]
    {
        if (orb.turning) physics.releaseAttitude(index);
        orb.turning = false;
    };

    const bool ready = orb.turning ? body.holdsAttitude && glm::length(body.velocity) < SHOVED
                                   : body.asleep || body.stillTime > SETTLED_TIME;
    if (!orb.faceTowards || !ready || uprightness(body) < std::cos(2.0f * MAX_TILT))
    {
        letGo();
        return;
    }

    constexpr float CLOSE_ENOUGH = glm::radians(4.0f);
    const glm::vec2 towards = *orb.faceTowards - flat(body.position);
    if (std::abs(angleTo(of(body.orientation), towards)) < CLOSE_ENOUGH)
    {
        letGo();
        return;
    }

    // The body lags a little behind the attitude it turns to
    const glm::vec2 heading = of(orb.turning ? body.attitude : body.orientation);
    const float     left    = angleTo(heading, towards);
    orb.turning = true;

    const float most = 3.0f / std::sqrt(body.groundRadius) * dt; // Radians
    physics.holdAttitude(index, facing(rotated(heading, glm::clamp(left, -most, most))), true);
}

void OrbBehaviour::wander(const OrbBody& body, COrb& orb, const OrbMovement& movement, const World& world)
{
    constexpr float STEEPEST = 0.85f; // As the height of the ground's normal, about 32 degrees
    const float furthest = movement.roam * std::sqrt(body.groundRadius);

    for (int attempt = 0; attempt < 8; ++attempt)
    {
        const float angle = random(0.0f, glm::two_pi<float>());
        const glm::vec2 goal = flat(body.position)
                             + glm::vec2(std::cos(angle), std::sin(angle)) * (furthest * random(0.4f, 1.0f));
        const OrbPhysics::Ground there = world.ground(goal.x, goal.y);
        if (there.height < world.waterAt(goal) + SHORE || there.normal.y < STEEPEST) continue;

        setGoal(orb, goal, 0.5f + body.groundRadius);
        return;
    }
    stop(orb, movement); // Nowhere to go; try again later
}

void OrbBehaviour::bounce(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                          const World& world, float dt)
{
    const OrbBody& body  = physics.bodies()[index];
    OrbTrip&       trip  = orb.trip;
    const float    size  = std::sqrt(body.groundRadius); // Speeds and times both grow with this
    const glm::vec2 here = flat(body.position);
    const glm::vec2 toGoal = trip.goal - here;
    const float distance = glm::length(toGoal);

    if ((distance < trip.arrivalDistance && body.supported) || !progresses(trip, distance, dt))
    {
        stop(orb, movement);
        return;
    }
    const glm::vec2 direction = rotated(toGoal / std::max(distance, 0.001f), trip.detour);

    trip.brakeTime -= dt;
    if (body.holdsAttitude)
    {
        // Knocked over: tumble until it stops
        if (trip.brakeTime <= 0.0f && glm::length(body.spin) * body.groundRadius > KNOCKED_SPEED)
        {
            physics.releaseAttitude(index);
            return;
        }
        physics.holdAttitude(index, facing(direction), true);
    }
    else
    {
        // On a slope it would never come to rest by itself, so it digs in after a while
        trip.looseTime += dt;
        const bool settled = body.asleep || body.stillTime > SETTLED_TIME;
        if (!settled && (trip.looseTime < LOOSE_TIME || !body.supported)) return;
        trip.looseTime = 0.0f;
        trip.brakeTime = BRAKE_TIME;
        const bool fallen = uprightness(body) < std::cos(HOP_TILT);
        physics.holdAttitude(index, facing(direction), true);
        if (fallen && settled) physics.pushOff(index, hopToTurn(physics, body));
        return;
    }

    const float gravity  = physics.settings.gravity;
    const float strength = movement.strength * size;
    const float flatRange = strength * strength * std::sin(2.0f * glm::radians(movement.angle)) / gravity;
    if (body.supported)
    {
        const glm::vec2 next = here + direction * std::min(flatRange, distance);
        trip.aim = glm::vec3(next.x, world.ground(next.x, next.y).height, next.y);
    }

    if (!body.supported || trip.sincePush < size / movement.rate) return;

    // Landed much too soon: something is in the way, so go around it
    if (trip.expectedHop > 0.0f)
    {
        const bool blocked = glm::distance(here, trip.pushedFrom) < trip.expectedHop * 0.3f
                          && body.submerged <= 0.0f; // Water slows it down as well
        trip.expectedHop = 0.0f;
        if (blocked)
        {
            // Keep to one side, turning further away each time that fails
            constexpr float WIDEST = 2.2f;
            if (trip.detourSide == 0.0f) trip.detourSide = random(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
            trip.detour     = trip.detourSide * std::min(std::abs(trip.detour) + random(0.6f, 1.2f), WIDEST);
            trip.detourHops = 2;
        }
        else if (trip.detourHops > 0) --trip.detourHops;
        else trip.detour = 0.0f;
        return; // Turn that way first
    }
    const glm::vec3 forward = body.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    if (glm::dot(glm::vec2(forward.x, forward.z), direction) < 0.9f) return;

    const OrbPhysics::Ground ground = world.ground(here.x, here.y);
    const auto climb = [&](float ahead) // Slope up to a point that far ahead
    {
        const glm::vec2 there = here + direction * ahead;
        return (world.ground(there.x, there.y).height - ground.height) / ahead;
    };

    // Rolling saves effort where it is downhill for a while, and straight towards the goal
    constexpr float WORTH_ROLLING = 8.0f; // Metres
    const glm::vec2 downhill(ground.normal.x, ground.normal.z);
    const float steepEnough = -std::tan(glm::radians(std::min(movement.rollSlope, 89.0f)));
    if (distance > WORTH_ROLLING + trip.arrivalDistance
        && climb(WORTH_ROLLING * 0.5f) < steepEnough && climb(WORTH_ROLLING) < steepEnough
        && ground.height + climb(WORTH_ROLLING) * WORTH_ROLLING > world.waterAt(here + direction * WORTH_ROLLING) + SHORE
        && glm::dot(downhill, direction) > 0.7f * glm::length(downhill))
    {
        physics.tuck(index);
        const glm::vec2 start = direction * (strength * 0.4f);
        physics.pushOff(index, glm::vec3(start.x, 0.0f, start.y) - body.velocity);
        trip.mood = OrbMood::Rolling;
        trip.sincePush = 0.0f;
        return;
    }

    // Aim relative to the slope, and no harder than it takes to reach the goal
    const float slope = climb(std::max(std::min(flatRange, distance), 0.1f));
    const float usual = glm::radians(movement.angle);
    const float furthest = glm::quarter_pi<float>() + std::atan(slope) * 0.5f; // Any steeper only loses distance
    const float angle = std::max(std::min(usual + std::atan(slope), std::max(usual, furthest)), glm::radians(15.0f));
    const float along = std::cos(angle), up = std::sin(angle);
    const float drop  = up / along - slope; // How far the straight line ahead rises from the slope, per metre
    const float speed = drop > 0.0f
        ? std::min(strength, std::sqrt(gravity * distance / (2.0f * along * along * drop))) : strength;
    const float hop   = std::max(2.0f * speed * speed * along * along * drop / gravity, 0.0f);

    const glm::vec2 landing = here + direction * hop;
    const float landingHeight = world.ground(landing.x, landing.y).height;
    trip.sincePush = 0.0f;
    if (landingHeight < world.waterAt(landing) + SHORE && landingHeight < ground.height)
    {
        trip.detour = random(-glm::pi<float>(), glm::pi<float>()); // Look for a way around the water
        return;
    }

    physics.pushOff(index, glm::vec3(direction.x * along, up, direction.y * along) * speed - body.velocity);
    trip.aim         = glm::vec3(landing.x, landingHeight, landing.y);
    trip.pushedFrom  = here;
    trip.expectedHop = hop;
}

void OrbBehaviour::roll(OrbPhysics& physics, int index, COrb& orb, const World& world, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    OrbTrip& trip = orb.trip;
    const glm::vec2 toGoal = trip.goal - flat(body.position);
    const float distance = glm::length(toGoal);
    const float speed    = glm::length(body.velocity);

    constexpr float ASTRAY = 3.0f; // Metres
    const bool slowed  = trip.sincePush > 1.0f && speed < 1.0f;
    const bool astray  = distance > trip.closest + ASTRAY;
    // Braking at grip * gravity takes this far
    const float brakingDistance = speed * speed / (2.0f * physics.settings.grip * physics.settings.gravity);
    const glm::vec2 ahead  = flat(body.position)
        + flat(glm::dvec3(body.velocity)) * ((brakingDistance + 2.0f) / std::max(speed, 0.1f));
    const bool shore   = world.ground(ahead.x, ahead.y).height < world.waterAt(ahead) + SHORE;
    const bool arrives = distance < trip.arrivalDistance + brakingDistance;
    const bool goesOn  = progresses(trip, distance, dt);
    if (goesOn && !slowed && !astray && !shore && !arrives) return;

    // Dig in, and take it from there in bounces
    trip.mood        = OrbMood::Bouncing;
    trip.brakeTime   = BRAKE_TIME;
    trip.sincePush   = 0.0f;
    trip.expectedHop = 0.0f;
    trip.closest     = distance;
    trip.stuckTime   = 0.0f;
    physics.holdAttitude(index, facing(toGoal / std::max(distance, 0.001f)), true);
}

void OrbBehaviour::rightItself(OrbPhysics& physics, int index, COrb& orb, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    const float upwards = uprightness(body);

    if (body.holdsAttitude)
    {
        orb.trip.brakeTime -= dt;
        const bool tumbling = orb.trip.brakeTime <= 0.0f
                           && glm::length(body.spin) * body.groundRadius > TUMBLE_SPEED;
        const bool finished = upwards > std::cos(UPRIGHT) && body.stillTime > STEADY_TIME;
        if (tumbling || finished) physics.releaseAttitude(index);
        return;
    }

    if (!body.asleep && body.stillTime < SETTLED_TIME)
    {
        // A roll soon ends by itself on the flat, but on a hill it has to dig in
        constexpr float PATIENCE = 2.0f * LOOSE_TIME;
        orb.getUpDelay = -1.0f;
        orb.trip.looseTime += dt;
        const bool slipsBack = orb.trip.ashore && !body.shoved; // It only just got out of the sea
        if ((orb.trip.looseTime < PATIENCE && !slipsBack) || !body.supported) return;
        orb.trip.looseTime = 0.0f;
        orb.trip.brakeTime = BRAKE_TIME;
        physics.holdAttitude(index, upright(body.orientation), true);
        return;
    }
    orb.trip.looseTime = 0.0f;
    if (upwards > std::cos(MAX_TILT))
    {
        orb.getUpDelay = -1.0f;
        return;
    }

    // Lie there for a moment first, each for a different time
    if (orb.getUpDelay < 0.0f) orb.getUpDelay = random(0.4f, 1.8f);
    orb.getUpDelay -= dt;
    if (orb.getUpDelay > 0.0f) return;

    orb.getUpDelay = -1.0f;
    physics.holdAttitude(index, upright(body.orientation));
    if (upwards < std::cos(HOP_TILT)) physics.pushOff(index, hopToTurn(physics, body));
}
