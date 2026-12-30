// The part of OrbBehaviour that flies

#include "environment/OrbBehaviour.h"
#include "ecs/ComponentTypes.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/OrbMovement.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>

using namespace Heading;

namespace {

constexpr float PROP_HEIGHT = 7.0f; // Metres. Only bridges are solid above it: of tall trees, just the lower part of the trunk is
constexpr float WINGSPAN    = 2.5f; // Radii from the centre to a wing tip
constexpr float FLATTEST    = 0.97f; // Height of the ground's normal; about 14 degrees. Steeper is no place to land
constexpr float OUT_OF_TIME = 45.0f; // Seconds to reach a place before trying another

/// Highest ground or sea on the way to a point.
float highestBetween(const OrbBehaviour::World& world, glm::vec2 from, glm::vec2 to)
{
    constexpr int SAMPLES = 4;
    float highest = world.seaLevel;
    for (int i = 0; i <= SAMPLES; ++i)
    {
        const glm::vec2 p = glm::mix(from, to, static_cast<float>(i) / SAMPLES);
        highest = std::max({ highest, world.ground(p.x, p.y).height, world.waterAt(p) });
    }
    return highest;
}

/// The way out from between the props within a distance of a point, or zero if there are none.
glm::vec2 awayFromProps(const OrbBehaviour::World& world, glm::vec2 point, float distance)
{
    glm::vec2 away(0.0f);
    const glm::vec3 trunk(point.x, world.ground(point.x, point.y).height + 1.0f, point.y);
    world.props.forEachPropContact(trunk, distance, [&](const glm::vec3& normal, float depth, float)
    {
        away += flat(normal) * depth;
    });
    return away;
}

} // namespace

bool OrbBehaviour::isLandingPlace(glm::vec2 place, float radius, const World& world)
{
    const OrbPhysics::Ground there = world.ground(place.x, place.y);
    return there.height > world.waterAt(place) + 0.3f && there.normal.y > FLATTEST
        && awayFromProps(world, place, radius * WINGSPAN + 2.0f) == glm::vec2(0.0f);
}

void OrbBehaviour::chooseLeg(const OrbBody& body, COrb& orb, const OrbMovement& movement, const World& world)
{
    OrbTrip& trip = orb.trip;
    const glm::vec2 here = flat(body.position);
    const float furthest = movement.roam * std::sqrt(body.groundRadius);

    // The last leg ends on the ground, so it needs somewhere to land
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        const glm::vec2 goal = here + rotated({ furthest * random(0.4f, 1.0f), 0.0f }, random(0.0f, glm::two_pi<float>()));
        if (trip.legs <= 1 && !isLandingPlace(goal, body.groundRadius, world)) continue;
        --trip.legs;
        trip.goal = goal;
        break;
    }
    trip.legLength = std::max(glm::distance(here, trip.goal), 1.0f);
    trip.legTime   = 0.0f;
    trip.closest   = std::numeric_limits<float>::max();
    trip.swoops    = random(0.0f, 1.0f) < 0.6f;
    trip.legHeight = random(0.7f, 1.3f);
}

void OrbBehaviour::takeOff(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world)
{
    const OrbBody& body = physics.bodies()[index];
    orb.trip = OrbTrip{};
    orb.trip.mood = OrbMood::Flying;
    orb.trip.legs = std::uniform_int_distribution<int>(3, 6)(m_rng);
    orb.trip.goal = flat(body.position);
    orb.getUpDelay = -1.0f;
    chooseLeg(body, orb, movement, world);
    spring(physics, index);
}

void OrbBehaviour::spring(OrbPhysics& physics, int index)
{
    const OrbBody& body = physics.bodies()[index];
    const glm::vec2 forward = of(body.orientation);
    const float size = std::sqrt(body.groundRadius);
    physics.holdAttitude(index, facing(forward), true);
    physics.pushOff(index, glm::vec3(forward.x, 3.0f, forward.y) * size);
}

void OrbBehaviour::setFlightGoal(OrbPhysics& physics, int index, COrb& orb, glm::vec2 goal)
{
    const bool grounded = physics.bodies()[index].supported;
    orb.trip = OrbTrip{};
    orb.trip.mood = OrbMood::Flying;
    orb.trip.goal = goal;
    orb.trip.legLength = std::max(glm::distance(flat(physics.bodies()[index].position), goal), 1.0f);
    orb.getUpDelay = -1.0f;
    if (grounded) spring(physics, index);
}

void OrbBehaviour::land(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement)
{
    physics.setEffort(index, glm::vec3(0.0f));
    physics.holdAttitude(index, facing(of(physics.bodies()[index].orientation)), true);
    stop(orb, movement);
    orb.trip.brakeTime = 2.0f;
}

void OrbBehaviour::fly(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                       const World& world, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    OrbTrip& trip = orb.trip;
    trip.legTime += dt;

    // Knocked out of the air: tumble for a moment, then carry on
    constexpr float STUNNED = 0.8f;
    if (!body.holdsAttitude)
    {
        trip.looseTime += dt;
        physics.setEffort(index, glm::vec3(0.0f));
        if (trip.looseTime < STUNNED) return;
        trip.looseTime = 0.0f;
        if (body.supported) spring(physics, index);
    }

    if (trip.mood == OrbMood::Landing && body.supported)
    {
        const glm::vec2 here = flat(body.position);
        if (world.ground(here.x, here.y).height > world.waterAt(here))
        {
            land(physics, index, orb, movement);
            return;
        }
    }
    if (trip.legTime > OUT_OF_TIME)
    {
        trip.mood = OrbMood::Flying;
        trip.legs = std::max(trip.legs, 1);
        chooseLeg(body, orb, movement, world);
    }

    const bool  landing = trip.mood == OrbMood::Landing;
    const float height  = landing ? world.ground(trip.goal.x, trip.goal.y).height : static_cast<float>(body.position.y);
    trip.aim = glm::vec3(trip.goal.x, height, trip.goal.y);

    if (movement.flight == OrbFlight::Glide) glide(physics, index, orb, movement, world);
    else                                     hover(physics, index, orb, movement, world, dt);
}

void OrbBehaviour::glide(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement, const World& world)
{
    const OrbBody& body   = physics.bodies()[index];
    OrbTrip&       trip   = orb.trip;
    const float gravity   = physics.settings.gravity;
    const float cruise    = movement.speed * std::sqrt(body.groundRadius);
    const float steepest  = gravity * std::tan(glm::radians(movement.bank)); // Sideways pull of the tightest turn
    const float turnRadius = cruise * cruise / steepest;

    const glm::vec2 here     = flat(body.position);
    const glm::vec2 velocity = flat(body.velocity);
    const float     speed    = glm::length(velocity);
    const glm::vec2 heading  = speed > 0.5f ? velocity / speed : of(body.orientation);

    float distance = glm::distance(trip.goal, here);
    if (trip.mood == OrbMood::Flying)
    {
        // Come down along a shallow slope, once lined up with the landing place
        constexpr float APPROACH = 3.5f; // Metres along the ground per metre of height
        const float lineUp = std::abs(angleTo(heading, trip.goal - here));
        if (trip.legs > 0 && distance < std::max(turnRadius * 1.3f, 5.0f))
        {
            chooseLeg(body, orb, movement, world);
            distance = glm::distance(trip.goal, here);
        }
        else if (trip.legs == 0 && lineUp < 0.3f && distance < movement.height * APPROACH)
        {
            trip.mood = OrbMood::Landing;
            trip.legLength = std::max(distance, 1.0f);
            trip.closest   = distance;
        }
    }
    const bool landing = trip.mood == OrbMood::Landing;

    // Height above whatever is on the way
    const glm::vec2 ahead   = here + heading * std::max(speed, cruise * 0.5f) * 2.0f;
    const float     floor   = landing ? world.ground(here.x, here.y).height : highestBetween(world, here, ahead);
    const float     lowest  = 1.5f + WINGSPAN * body.groundRadius;
    const float     altitude = static_cast<float>(body.position.y) - floor;
    const float     usual   = std::max(movement.height * trip.legHeight, lowest);

    float wanted = usual;
    if (landing)
    {
        // Lower the nearer it gets, and straight on down if it flies past
        trip.closest = std::min(trip.closest, distance);
        const bool past = distance > trip.closest + 1.0f;
        wanted = past ? -1.0f : usual * std::min(trip.closest / trip.legLength, 1.0f) - 1.0f;
    }
    else if (trip.swoops)
    {
        const float part = glm::clamp(1.0f - distance / trip.legLength, 0.0f, 1.0f);
        const float dip  = std::sin(part * glm::pi<float>());
        wanted = std::max(usual - movement.swoop * dip * dip, lowest);
    }

    // Turn towards the goal. When it is close and behind, fly on first or it would circle for ever
    const float error = angleTo(heading, trip.goal - here);
    const float tightest = steepest / std::max(speed, 2.0f); // Radians per second
    const bool  tooClose = distance < turnRadius * 2.0f && std::abs(error) > 1.0f;
    float turn = tooClose ? 0.0f : glm::clamp(error * 1.5f, -tightest, tightest);

    if (altitude < PROP_HEIGHT + lowest)
    {
        for (const float seconds : { 0.4f, 0.9f, 1.5f, 2.2f })
        {
            const glm::vec2 away = awayFromProps(world, here + heading * speed * seconds,
                                                 WINGSPAN * body.groundRadius + 1.5f);
            if (away == glm::vec2(0.0f)) continue;
            turn = angleTo(heading, away) < 0.0f ? -tightest : tightest;
            if (!landing) wanted = std::max(wanted, PROP_HEIGHT + lowest);
            break;
        }
    }

    // Height given up in a dive comes back as speed, and the other way round
    float pace = cruise;
    if (landing) pace *= glm::mix(0.6f, 1.0f, glm::clamp(altitude / usual, 0.0f, 1.0f));
    else         pace = glm::clamp(std::sqrt(std::max(cruise * cruise + 1.2f * gravity * (usual - altitude), 0.0f)),
                                   cruise * 0.7f, cruise * 1.7f);

    const float climb = glm::clamp((wanted - altitude) * 1.2f, -0.6f * cruise, 0.45f * cruise);
    const glm::vec2 right = rotated(heading, glm::half_pi<float>());
    const glm::vec2 pull  = heading * glm::clamp((pace - speed) * 1.5f, -6.0f, 8.0f) + right * (turn * speed);
    const float     lift  = glm::clamp((climb - body.velocity.y) * 3.0f, -gravity, 1.5f * gravity);
    physics.setEffort(index, { pull.x, gravity + lift, pull.y });

    // Look where it goes, and lean into the turn
    const float pitch = std::atan2(body.velocity.y, std::max(speed, 1.0f));
    const float bank  = std::atan(turn * speed / gravity) * (landing ? glm::clamp(altitude / lowest, 0.0f, 1.0f) : 1.0f);
    physics.holdAttitude(index, facing(heading)
        * glm::angleAxis(landing ? pitch * 0.4f : pitch, glm::vec3(1.0f, 0.0f, 0.0f))
        * glm::angleAxis(-bank, glm::vec3(0.0f, 0.0f, 1.0f)), true);
}

void OrbBehaviour::hover(OrbPhysics& physics, int index, COrb& orb, const OrbMovement& movement,
                         const World& world, float dt)
{
    const OrbBody& body  = physics.bodies()[index];
    OrbTrip&       trip  = orb.trip;
    const float gravity  = physics.settings.gravity;
    const float fastest  = movement.speed * std::sqrt(body.groundRadius);
    const glm::vec2 here = flat(body.position);

    // Hang in the air for a while at every stop
    const glm::vec2 toGoal = trip.goal - here;
    const float distance   = glm::length(toGoal);
    if (trip.mood == OrbMood::Flying && distance < 1.0f)
    {
        if (trip.pause < 0.0f) trip.pause = random(0.5f, 3.0f);
        trip.pause -= dt;
        if (trip.pause <= 0.0f)
        {
            trip.pause = -1.0f;
            if (trip.legs > 0) chooseLeg(body, orb, movement, world);
            else               trip.mood = OrbMood::Landing;
        }
    }
    const bool landing = trip.mood == OrbMood::Landing;

    glm::vec2 wanted = distance > 0.01f ? toGoal / distance * std::min(fastest, distance * 1.2f) : glm::vec2(0.0f);
    const float floor    = highestBetween(world, here, here + flat(body.velocity) * 1.5f);
    const float altitude = static_cast<float>(body.position.y) - floor;
    const float clearance = WINGSPAN * 0.5f * body.groundRadius + 1.0f;
    float height = std::max(movement.height * trip.legHeight, clearance);

    if (altitude < PROP_HEIGHT + clearance)
    {
        // Around the props, keeping to one side
        const glm::vec2 away = awayFromProps(world, here + wanted * 0.8f, clearance + 1.5f);
        if (away != glm::vec2(0.0f))
        {
            const glm::vec2 out  = glm::normalize(away);
            const float     side = angleTo(out, wanted) < 0.0f ? -1.0f : 1.0f;
            wanted = (out + rotated(out, side * glm::half_pi<float>())) * (fastest * 0.6f);
        }
    }

    // A slow bob, different for each
    const float sway  = std::sin(trip.legTime * 2.5f + static_cast<float>(index)) * 0.25f;
    const float climb = landing ? -glm::clamp(altitude * 0.8f, 0.5f, 2.0f)
                                : glm::clamp((height - altitude) * 1.5f, -0.6f * fastest, 0.6f * fastest) + sway;
    const glm::vec2 pull = glm::clamp((wanted - flat(body.velocity)) * 2.5f, -9.0f, 9.0f);
    const float     lift = glm::clamp((climb - body.velocity.y) * 4.0f, -gravity, 1.5f * gravity);
    physics.setEffort(index, { pull.x, gravity + lift, pull.y });

    // It looks where it likes, whichever way it moves
    constexpr float TURN_RATE = 2.5f; // Radians per second
    trip.lookTime -= dt;
    if (trip.lookTime <= 0.0f)
    {
        trip.lookTime = random(1.5f, 4.0f);
        trip.look = random(0.0f, 1.0f) < 0.5f && distance > 1.0f
            ? toGoal / distance : rotated({ 1.0f, 0.0f }, random(0.0f, glm::two_pi<float>()));
    }
    const glm::vec2 looking = trip.looking == glm::vec2(0.0f) ? of(body.orientation) : trip.looking;
    const float left = angleTo(looking, trip.look);
    trip.looking = rotated(looking, glm::clamp(left, -TURN_RATE * dt, TURN_RATE * dt));

    // Tip a little towards where it is pulling
    const float pulling = glm::length(pull);
    glm::quat attitude = facing(trip.looking);
    if (pulling > 0.01f && !landing)
    {
        const float lean = std::min(std::atan(pulling / gravity), glm::radians(movement.bank));
        attitude = glm::angleAxis(lean, glm::vec3(pull.y, 0.0f, -pull.x) / pulling) * attitude;
    }
    physics.holdAttitude(index, attitude, true);
}
