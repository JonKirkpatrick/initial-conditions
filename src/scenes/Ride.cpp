#include "scenes/Ride.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "ecs/EntityManager.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"
#include "scenes/Orbs.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>

Ride::Ride(EntityManager& entities, const Land& land, const CollisionWorld& collision, Orbs& orbs, Vehicles& vehicles, PlayedCharacter& played,
           const SoAEntityHandle& player, const SoAEntityHandle& camera)
    : m_entityManager(entities), m_land(land), m_collision(collision), m_orbs(orbs), m_vehicles(vehicles), m_played(played)
    , m_player(player), m_camera(camera)
{
}

bool Ride::useVehicle()
{
    if (!m_played.playsCharacter()) return false;
    if (m_riding == Riding::Seated)
    {
        const Vehicle& vehicle = m_vehicles.at(m_ridden);
        if (vehicle.build().flies && m_vehicles.isHighUp(vehicle)) return true; // Nobody gets out up here
        m_riding = Riding::Stopping;
        return true;
    }
    if (m_riding != Riding::No) return true; // Busy

    constexpr float REACH = 1.5f, IN_VIEW = 0.4f; // Metres from its end, cosine of the angle from straight ahead
    const glm::vec3 self = toGLMVec3(m_entityManager.getTransform(m_played.character()).pos);
    float nearest = REACH;
    int   chosen  = -1;
    for (int i = 0; i < static_cast<int>(m_vehicles.all().size()); ++i)
    {
        const Vehicle&  vehicle  = m_vehicles.at(i);
        const glm::vec3 offset   = vehicle.position() - self;
        const float     distance = glm::length(glm::vec2(offset.x, offset.z));
        const float     away     = distance - std::max(vehicle.build().reach.x, vehicle.build().reach.y);
        if (away >= nearest || std::abs(offset.y) > 2.4f
            || glm::dot(glm::vec2(offset.x, offset.z), m_played.m_characterControl.heading()) < distance * IN_VIEW) continue;
        nearest = away;
        chosen  = i;
    }
    if (chosen < 0) return false;

    m_ridden    = chosen;
    m_riding    = Riding::Entering;
    m_hopped    = 0.0f;
    m_hopEnd    = self;
    m_hopFacing = m_entityManager.getTransform(m_played.character()).orientation();
    m_lookingTo = m_played.m_characterControl.heading(); // A walker turns to the driver, not the other way round
    m_lookingUp = 0.0f;
    const int body = m_entityManager.getOrb(m_played.character()).body;
    if (body >= 0) m_orbs.removeOrbBody(body);
    m_entityManager.getTransform(m_played.character()).velocity = { 0.0f, 0.0f, 0.0f };
    return true;
}

std::optional<Vehicles::Driver> Ride::driver()
{
    if (m_riding == Riding::No) return std::nullopt;
    const Vehicle& vehicle = m_vehicles.at(m_ridden);
    const Vehicle::Build& build = vehicle.build();

    Vehicle::Wish wish;
    wish.facing = m_riding == Riding::Entering ? m_lookingTo : vehicle.heading();
    wish.stop   = true;
    wish.open   = m_riding == Riding::Entering || m_riding == Riding::Leaving;
    if (m_riding == Riding::Seated)
    {
        const auto& input = m_entityManager.getInput(m_player);
        wish.stop = false;
        // What walks goes where the stick points. Anything else has pedals, and the stick only steers
        const bool walks = build.turnsToLook && !build.flies;
        const sf::Vector2f course = input.course();
        const float pedals = static_cast<float>(input.forward) - static_cast<float>(input.backward || input.brake) + input.pedals;
        wish.way  = { course.x, walks ? course.y : std::clamp(pedals, -1.0f, 1.0f) };
        if (build.turnsToLook && glm::length(wish.way) > 1.0f) wish.way = glm::normalize(wish.way);
        wish.facing = m_lookingTo;
        wish.byHand = build.flies && m_fliesByHand;
        if (wish.byHand)
        {
            wish.stick  = { input.flying.x, input.flying.y };
            wish.rudder = static_cast<float>(input.rudderRight) - static_cast<float>(input.rudderLeft);
        }
        wish.run    = input.sprint || (walks && input.runs());
        wish.jump   = input.jump;
        wish.dive   = input.crouch;
        constexpr float GUNS_DOWN = -0.35f, GUNS_UP = 0.6f; // Radians
        wish.aim    = build.flies ? m_lookingUp : std::clamp(m_lookingUp, GUNS_DOWN, GUNS_UP);
    }

    return Vehicles::Driver{
        .index = m_ridden,
        .wish  = wish,
        .isIn  = m_riding == Riding::Seated || m_riding == Riding::Stopping,
        .moved = [this](const Vehicle& vehicle, float turned, float dt)
        {
            const Vehicle::Build& build = vehicle.build();
            if (build.flies)
            {
                m_lookingTo = Heading::rotated(m_lookingTo, vehicle.steered());
                if (m_riding == Riding::Stopping && m_vehicles.isHighUp(vehicle)) m_riding = Riding::Seated; // Rolled off a cliff
            }
            if (!build.turnsToLook || (build.flies && m_riding == Riding::Entering)) lookFromVehicle(vehicle, turned, dt);
        } };
}

void Ride::lookFromVehicle(const Vehicle& vehicle, float turned, float dt)
{
    // The view turns along. Without a hand on the mouse it goes back to the way ahead
    constexpr float PATIENCE = 1.2f, MOVING = 2.0f, EASING = 3.0f; // Seconds, metres per second, per second
    m_lookingTo    = Heading::rotated(m_lookingTo, turned);
    m_sinceLooked += dt;
    const bool isMoving = glm::length(vehicle.velocity()) > MOVING;
    if (m_riding != Riding::Entering && !(m_sinceLooked > PATIENCE && isMoving)) return;

    const float share = 1.0f - std::exp(-EASING * (m_riding == Riding::Entering ? 2.0f : 1.0f) * dt);
    m_lookingTo  = Heading::rotated(m_lookingTo, Heading::angleTo(m_lookingTo, vehicle.heading()) * share);
    m_lookingUp -= m_lookingUp * share;
}

void Ride::carryRider(float dt)
{
    const Vehicle& vehicle = m_vehicles.at(m_ridden);
    auto&         t      = m_entityManager.getTransform(m_played.character());
    const float   radius = m_entityManager.getOrb(m_played.character()).radius;
    const glm::vec3 seat = vehicle.onBody(vehicle.build().seat + glm::vec3(0.0f, radius, 0.0f));
    const glm::quat body = vehicle.body().rotation;

    if (m_riding == Riding::Stopping && vehicle.canLeave())
    {
        m_riding    = Riding::Leaving;
        m_hopped    = 0.0f;
        m_hopEnd    = spotBeside(vehicle);
        m_hopFacing = Heading::facing(vehicle.heading());
    }

    constexpr float HOP_TIME = 0.55f, HOP_HEIGHT = 0.75f; // Seconds, metres above the straight way
    constexpr float WIDE_OPEN = 0.8f;                     // Share of the canopy's way
    const bool  isHopping = m_riding == Riding::Entering || m_riding == Riding::Leaving;
    if (!isHopping || m_hopped > 0.0f || vehicle.opening() > WIDE_OPEN) m_hopped = std::min(m_hopped + dt / HOP_TIME, 1.0f);
    const float inSeat    = !isHopping ? 1.0f : m_riding == Riding::Entering ? m_hopped : 1.0f - m_hopped;
    const float arc       = isHopping ? 4.0f * HOP_HEIGHT * m_hopped * (1.0f - m_hopped) : 0.0f;
    const glm::vec3 place = glm::mix(m_hopEnd, seat, inSeat) + glm::vec3(0.0f, arc, 0.0f);
    t.pos = { place.x, place.y, place.z };
    t.setOrientation(glm::slerp(m_hopFacing, body, glm::smoothstep(0.0f, 1.0f, inSeat)));
    m_played.m_characterControl.reset(vehicle.build().turnsToLook ? m_lookingTo : vehicle.heading());

    if (m_riding == Riding::Entering && m_hopped >= 1.0f) m_riding = Riding::Seated;
    if (m_riding == Riding::Leaving && m_hopped >= 1.0f)
    {
        // On its own again. The physics takes over with the next frame
        m_riding   = Riding::No;
        m_ridden   = -1;
        t.velocity = { 0.0f, 0.0f, 0.0f };
        m_played.m_characterControl.reset(Heading::of(t.orientation()));
        for (const char* foot : { "FootLeft", "FootRight" }) Assets::Instance().getSound(foot).setPitch(1.0f);
        Assets::Instance().getSound("Engine").stop();
    }
    followCharacter();
}

std::optional<Figure::Seat> Ride::seat() const
{
    if (m_riding == Riding::No) return std::nullopt;
    const Vehicle&       vehicle = m_vehicles.at(m_ridden);
    const Vehicle::Grip& grip    = vehicle.build().grip;
    const Vehicle::PlacedPart part = vehicle.part(grip.part);

    Figure::Seat seat{ .place = vehicle.onBody(vehicle.build().seat), .grips = {}, .ways = {},
                       .in = isSeated() ? 1.0f : m_riding == Riding::Entering ? m_hopped : 1.0f - m_hopped };
    for (int i = 0; i < 2; ++i)
    {
        const glm::vec3 side(i == 0 ? 1.0f : -1.0f, 1.0f, 1.0f);
        seat.grips[i] = part.joint.position + part.joint.rotation * (grip.place * side - part.pivot);
        seat.ways[i]  = part.joint.rotation * (grip.way * side);
    }
    return seat;
}

glm::vec3 Ride::spotBeside(const Vehicle& vehicle)
{
    constexpr float AWAY = 0.55f; // Metres from its side to the middle of the character
    const float     radius = m_entityManager.getOrb(m_played.character()).radius;
    const glm::vec2 ahead  = vehicle.heading(), left(ahead.y, -ahead.x);
    const glm::vec2 reach  = vehicle.build().reach + AWAY;
    const glm::vec3 at     = vehicle.position();

    glm::vec3 best(0.0f);
    float     least = std::numeric_limits<float>::max();
    const float     door   = vehicle.build().door; // Behind its wings, and further away from its tail
    for (const glm::vec2 way : { left * reach.x - ahead * door, -left * reach.x - ahead * door, -ahead * (reach.y + door), ahead * reach.y })
    {
        const glm::vec2 spot = glm::vec2(at.x, at.z) + way;
        const float floating = vehicle.isAfloat() ? m_land.seaAt(spot.x, spot.y).height - radius : -1.0e9f; // Swims beside it
        const glm::vec3 centre(spot.x, std::max(m_land.floorAt(spot.x, at.y + 0.3f, spot.y), floating) + radius + 0.02f, spot.y);
        float trouble = std::abs(centre.y - radius - at.y); // Metres up or down, and far more for a prop
        m_collision.forEachPropContact(centre, radius, [&](const glm::vec3&, float depth, float) { trouble += 10.0f + depth; });
        if (trouble < least - 0.3f) { least = trouble; best = centre; }
    }
    return best;
}

void Ride::steerFlight(const Bindings::Feel& feel, float dt)
{
    const Vehicle* plane = flownVehicle();
    if (plane == nullptr)
    {
        m_fliesByHand = false;
        m_glance      = glm::vec2(0.0f);
        m_sinceGlance = 10.0f;
        m_handView    = 0.0f;
        m_upsideDown  = 0.0f;
        if (m_riding != Riding::No) m_flightHeading = m_vehicles.at(m_ridden).heading();
        return;
    }
    const auto&     input = m_entityManager.getInput(m_player);
    const glm::quat body  = plane->body().rotation;
    const glm::vec3 nose  = body * glm::vec3(0.0f, 0.0f, -1.0f);
    const float     climb = std::atan2(nose.y, std::hypot(nose.x, nose.z));

    // The mouse takes over once it is really moved, starting from where the nose points
    constexpr float MOVED = 2.0f, STEEPEST = 0.8f; // Pixels in a frame, radians
    if (m_fliesByHand && input.mouseDelta.length() > MOVED)
    {
        m_fliesByHand = false;
        m_lookingTo   = plane->heading();
        m_lookingUp   = std::clamp(climb, -STEEPEST, STEEPEST);
    }
    m_handView = std::clamp(m_handView + (m_fliesByHand && plane->isInAir() ? dt : -dt) * 2.5f, 0.0f, 1.0f);

    // Looking around lasts for as long as the stick is held, and then the view drifts back
    constexpr float ASIDE = 2.5f, UPWARDS = 0.9f, TURNING = 6.0f, RETURNING = 3.0f; // Radians, per second
    const float flips = feel.flipsLook ? -1.0f : 1.0f;
    glm::vec2 goal(input.glancing.x * ASIDE, -input.glancing.y * UPWARDS * flips);
    if (input.behind) goal = { glm::pi<float>(), 0.0f };
    const bool glances = goal != glm::vec2(0.0f);
    m_sinceGlance = glances ? 0.0f : m_sinceGlance + dt;
    m_glance += (goal - m_glance) * (1.0f - std::exp(-(glances ? TURNING : RETURNING) * dt));

    // Halfway through a loop its nose points back, but it does not fly back
    constexpr float STEEP = 1.0f, LASTING = 2.5f; // Radians, seconds
    const bool isOver = (body * glm::vec3(0.0f, 1.0f, 0.0f)).y < 0.0f;
    m_upsideDown = isOver ? m_upsideDown + dt : 0.0f;
    if (!m_fliesByHand || !(std::abs(climb) > STEEP || (isOver && m_upsideDown < LASTING))) m_flightHeading = plane->heading();

    constexpr float RUDDER = 0.6f; // Radians per second
    if (m_fliesByHand)
    {
        m_lookingTo = Heading::rotated(m_flightHeading, m_glance.x);
        m_lookingUp = std::clamp(climb * m_handView + m_glance.y, -1.2f, 1.2f);
    }
    else m_lookingTo = Heading::rotated(m_lookingTo, (static_cast<float>(input.rudderRight) - static_cast<float>(input.rudderLeft)) * RUDDER * dt);
}

void Ride::steerCharacter(sf::Vector2f looked, const Bindings::Feel& feel, float dt)
{
    steerFlight(feel, dt);
    auto& input = m_entityManager.getInput(m_player);
    constexpr float SENSITIVITY = 0.002f; // Radians per pixel, as on foot
    const bool  seesCockpit = m_riding != Riding::No && m_fromCockpit;
    const bool  flies       = m_riding != Riding::No && m_vehicles.at(m_ridden).build().flies;
    const float turn = looked.x * SENSITIVITY; // Clockwise
    if (m_riding != Riding::No && !m_fliesByHand)
    {
        constexpr float HIGHEST = 0.9f, LOWEST = -0.8f; // Radians
        m_lookingTo = Heading::rotated(m_lookingTo, turn);
        if (input.mouseDelta.length() > 0.5f || input.look.length() > 0.0f) m_sinceLooked = 0.0f;
        if (flies)
        {
            // Its nose follows the view, so that must not get too far ahead of it
            constexpr float FURTHEST = 1.5f; // Radians
            const glm::vec2 way  = m_vehicles.at(m_ridden).heading();
            const float     away = Heading::angleTo(way, m_lookingTo);
            if (std::abs(away) > FURTHEST) m_lookingTo = Heading::rotated(way, std::copysign(FURTHEST, away));
        }
        if (seesCockpit || flies) m_lookingUp = std::clamp(m_lookingUp - looked.y * SENSITIVITY, LOWEST, HIGHEST);
        else if (!flies) m_lookingUp *= std::exp(-4.0f * dt); // Nobody aims from behind
    }

    // Without a vehicle the player goes round the character
    FollowCamera& camera = m_played.m_followCamera;
    camera.orbits  = feel.orbits && m_riding == Riding::No;
    camera.focuses = input.focus && m_riding == Riding::No;
    if (camera.orbits) camera.orbit(turn);

    // Pushing the mouse away sinks the camera, and pulling it back raises it.
    // Hands wander up and down while they turn, so only what goes clearly up or down counts
    constexpr float TILTING = 0.001f, ORBITING = 0.0016f, WANDER = 0.35f; // Radians per pixel, share of the way sideways
    const bool  twoHands = m_riding == Riding::No && (feel.orbits || feel.leftTurns) && input.look != sf::Vector2f(); // One turns, the other tilts
    const float clear = std::max(std::abs(looked.y) - (twoHands || camera.orbits ? 0.0f : WANDER * std::abs(looked.x)), 0.0f);
    if (!seesCockpit && !flies) camera.tilt(-std::copysign(clear, looked.y) * (camera.orbits ? ORBITING : TILTING));
    input.mouseDelta = { 0.0f, 0.0f };

    m_played.steerCharacter(input, turn, dt);
}

const Vehicle* Ride::flownVehicle() const
{
    const bool sits = m_riding == Riding::Seated || m_riding == Riding::Stopping;
    return sits && m_vehicles.at(m_ridden).build().flies ? &m_vehicles.at(m_ridden) : nullptr;
}

void Ride::followCharacter()
{
    if (m_riding != Riding::No)
    {
        auto& t = m_entityManager.getTransform(m_player);
        const Vehicle& vehicle = m_vehicles.at(m_ridden);
        const glm::vec3 at = vehicle.position(), velocity = vehicle.velocity();
        t.pos      = { at.x, at.y, at.z };
        t.velocity = { velocity.x, velocity.y, velocity.z };
        t.setOrientation(Heading::facing(m_played.m_characterControl.heading()));
        return;
    }
    m_played.followCharacter();
}

FollowCamera::Subject Ride::characterSubject()
{
    FollowCamera::Subject subject = m_played.characterSubject();
    if (m_riding != Riding::No)
    {
        // Without the bouncing of a walk
        const Vehicle& vehicle = m_vehicles.at(m_ridden);
        if (m_riding == Riding::Seated || m_riding == Riding::Stopping)
            subject.position = glm::dvec3(vehicle.position()) + glm::dvec3(0.0, vehicle.build().seat.y + m_entityManager.getOrb(m_played.character()).radius, 0.0);
        subject.velocity  = vehicle.velocity();
        subject.supported = !vehicle.isInAir();
        subject.flying    = glm::smoothstep(0.0f, 1.0f, m_cameraFlying);
        constexpr float SLOW = 5.0f; // Metres per second
        subject.climb     = std::atan2(subject.velocity.y, std::max(glm::length(Heading::flat(subject.velocity)), SLOW));
    }
    subject.under = glm::smoothstep(0.0f, 1.0f, m_cameraUnder);
    return subject;
}

void Ride::updateFollowCamera(float dt, const Camera::Lens& lens)
{
    constexpr float DEEP = 1.35f, DIVING = 1.6f; // Metres, more than it plunges after a leap, and per second
    const bool dives = m_riding != Riding::No ? m_vehicles.at(m_ridden).depth() > DEEP : m_played.depth() > DEEP;
    m_cameraUnder    = std::clamp(m_cameraUnder + (dives ? dt : -dt) * DIVING, 0.0f, 1.0f);

    const bool flies = m_riding != Riding::No && m_vehicles.at(m_ridden).build().flies;
    m_cameraFlying   = std::clamp(m_cameraFlying + (flies && m_vehicles.at(m_ridden).isInAir() ? dt : -dt), 0.0f, 1.0f);

    const FollowCamera::Subject subject = characterSubject();
    FollowCamera::Subject filmed = subject;
    if (flownVehicle() != nullptr)
    {
        // Quicker round the aeroplane while the pilot looks around, and for a moment after that
        constexpr float QUICKER = 3.0f, AFTER = 1.5f, FURTHER = 0.8f; // Times, seconds, share of what the pilot asks for
        filmed.heading = Heading::rotated(m_flightHeading, m_glance.x);
        filmed.climb   = subject.climb * std::cos(m_glance.x) + m_glance.y / FURTHER;
        filmed.hurry   = m_sinceGlance < AFTER ? QUICKER : 1.0f;
    }
    m_played.updateFollowCamera(dt, subject, filmed, lens);
}

void Ride::updateCockpitCamera(float dt)
{
    const bool  goesIn = m_fromCockpit && (m_riding == Riding::Entering || m_riding == Riding::Seated || m_riding == Riding::Stopping);
    constexpr float MOVE_TIME = 0.8f; // Seconds
    m_inCockpit = std::clamp(m_inCockpit + (goesIn ? dt : -dt) / MOVE_TIME, 0.0f, 1.0f);
    if (m_inCockpit <= 0.0f) return;

    // The eyes are a bit behind those of the driver, so that the rim of the cockpit is in sight
    constexpr float     FELT = 0.65f, LEANING = 0.35f; // Share of the bouncing and leaning
    auto& camera = m_entityManager.getTransform(m_camera);
    auto& view   = m_entityManager.getCamera(m_camera);
    if (m_riding != Riding::No)
    {
        const Vehicle&  vehicle = m_vehicles.at(m_ridden);
        const glm::quat body    = vehicle.body().rotation;
        const glm::quat upright = Heading::facing(vehicle.heading());
        const glm::quat leaning = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), body * glm::inverse(upright), LEANING);
        m_cockpitEye  = vehicle.onBody(vehicle.build().eyes) - glm::vec3(0.0f, vehicle.sway() * (1.0f - FELT), 0.0f);
        m_cockpitView = leaning * Heading::facing(m_lookingTo) * glm::angleAxis(m_lookingUp, glm::vec3(1.0f, 0.0f, 0.0f));
        if (vehicle.build().flies)
        {
            // The horizon tilts with the wings, also upside down. The view leads the nose
            const glm::vec3 nose    = body * glm::vec3(0.0f, 0.0f, -1.0f), up = body * glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 level   = glm::cross(nose, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 right   = glm::length(level) > 0.01f ? glm::normalize(level) : body * glm::vec3(1.0f, 0.0f, 0.0f); // Not when it flies straight up
            const float     rolled  = std::atan2(glm::dot(up, right), glm::dot(up, glm::cross(right, nose)));
            m_cockpitView = glm::angleAxis(rolled, nose) * Heading::facing(m_lookingTo) * glm::angleAxis(m_lookingUp, glm::vec3(1.0f, 0.0f, 0.0f));
            const auto aside = [&](const glm::quat& from)
            {
                return from * glm::angleAxis(-m_glance.x, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(m_glance.y, glm::vec3(1.0f, 0.0f, 0.0f));
            };
            if (!m_fliesByHand) m_cockpitView = aside(m_cockpitView); // Otherwise they already look there
            if (m_handView > 0.0f) m_cockpitView = glm::slerp(m_cockpitView, aside(body), glm::smoothstep(0.0f, 1.0f, m_handView));
        }
    }

    const float     in       = glm::smoothstep(0.0f, 1.0f, m_inCockpit);
    const glm::vec3 outside  = toGLMVec3(camera.pos);
    glm::vec3       position = glm::mix(outside, m_cockpitEye, in);
    if (m_inCockpit < 1.0f) position.y = std::max(position.y, m_land.floorAt(position.x, position.y, position.z) + 0.3f);
    camera.pos = { position.x, position.y, position.z };
    camera.setOrientation(glm::slerp(camera.orientation(), m_cockpitView, in));

    constexpr float NEAREST = 0.1f; // Metres
    view.nearPlane = std::min(view.nearPlane, glm::mix(view.nearPlane, NEAREST, in));
}

std::optional<glm::vec3> Ride::hiddenDriver() const
{
    // Whoever drives must not block the view from the cockpit, but still casts a shadow
    if (m_riding == Riding::No) return std::nullopt;
    const sf::Vector3f& driver = m_entityManager.getTransform(m_played.character()).pos;
    const sf::Vector3f& eye    = m_entityManager.getTransform(m_camera).pos;
    const float room = m_entityManager.getOrb(m_played.character()).radius * 1.8f;
    if ((eye - driver).length() >= room) return std::nullopt;
    return toGLMVec3(driver);
}
