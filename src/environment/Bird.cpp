#include "environment/Bird.h"
#include "environment/Heading.h"
#include "environment/Limbs.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Limbs;

namespace {

constexpr float STANCE = 0.62f; // Share of the stride for which a foot is down
constexpr float LEAP   = 0.32f; // Seconds it crouches before it is off
constexpr float TUCKED = -0.9f, TRAILING = -1.45f; // Slope of the toes in flight

float part(float x) { return x - std::floor(x); }

/// Two bones in the plane of up and north, from one point to another. The bend is ahead when they go up, and below when they go ahead.
std::array<glm::vec3, 2> neckTo(float lower, float upper, const glm::vec3& target)
{
    const glm::vec3 to = flat(target);
    const float wide   = std::max(glm::length(to), 1.0e-4f);
    const float length = std::clamp(wide, std::abs(lower - upper) + 1.0e-3f, 0.999f * (lower + upper));
    const glm::vec3 along = to / wide, out(0.0f, along.z, -along.y);
    const float before = (lower * lower - upper * upper + length * length) / (2.0f * length);
    return { along * before + out * std::sqrt(std::max(lower * lower - before * before, 0.0f)), along * length };
}

/// The same on the other side.
glm::quat mirrored(const glm::quat& q) { return { q.w, q.x, -q.y, -q.z }; }

} // namespace

Bird::Frame Bird::Frame::of(const Model& model)
{
    Frame frame;
    for (const ModelNode& node : model.nodes())
    {
        for (int part = 0; part < PART_COUNT; ++part)
            if (node.name == PART_NAMES[part]) frame.joints[part] = node.origin;
        if (node.name == "eye") frame.eye = node.origin;
        if (node.name == "toe") frame.toe = node.origin;
    }
    return frame;
}

Bird::Bird(const Frame& frame, const Settings& settings, const Habits& habits, glm::vec2 place, glm::vec2 heading,
           std::uint32_t seed, const World& world)
    : Animal(habits, frame.joints[Head], place, heading, seed, world), settings(settings), m_frame(frame)
{
    m_ground = m_position.y;
    m_stays  = random(0.4f, 1.5f) * settings.stays;
    m_beat   = random(0.0f, 1.0f);
    for (int i = 0; i < 2; ++i)
    {
        const glm::vec3 at = m_position + turned(m_yaw) * rest(i);
        m_legs[i].place = { at.x, world.height(at.x, at.z), at.z };
        m_legs[i].hangs = rest(i);
    }
    for (int i = 0; i < 30; ++i) pose(world, 1.0f / 30.0f); // Settles on uneven ground
}

glm::vec3 Bird::rest(int leg) const { return { leg == 0 ? -m_frame.toe.x : m_frame.toe.x, 0.0f, m_frame.toe.z }; }

float Bird::hipHeight() const
{
    constexpr float STRETCHED = 0.95f; // It stands with its legs almost straight
    const float toes = m_frame.joints[ToesR].y;
    return toes + STRETCHED * (m_frame.joints[ShinR].y - toes);
}

// -------------------------------------------------------------------------
// On foot
// -------------------------------------------------------------------------

void Bird::walk(const World& world, float dt)
{
    const bool  going = m_doing == Doing::Going;
    const float off   = going ? wrapped(m_wantedYaw - m_yaw) : 0.0f;
    const float wanted = going ? settings.walkSpeed * std::clamp(1.35f - std::abs(off), 0.12f, 1.0f) : 0.0f;
    m_speed = stepTowards(m_speed, wanted, 2.5f * settings.walkSpeed * dt);
    m_yaw   = wrapped(m_yaw + std::clamp(off, -settings.turnSpeed * dt, settings.turnSpeed * dt));
    if (m_speed <= 0.0f) return;

    const glm::vec2 here = Heading::flat(m_position), wish = here + heading() * (m_speed * dt);
    glm::vec2 there = world.slide ? world.slide(here, wish, dt) : wish;
    const float floor = world.height(there.x, there.y);
    if (floor < world.waterAt(there) + 0.1f && floor < m_position.y) there = here; // It will not get its feet wet
    if (glm::distance(here, there) < 0.25f * m_speed * dt)
    {
        m_speed = std::min(m_speed, 0.3f * settings.walkSpeed); // Something is in the way
        m_tries += 5.0f * dt;
    }
    m_position.x = there.x;
    m_position.z = there.y;
}

void Bird::step(const World& world, float dt)
{
    constexpr float STEP = 0.30f; // Seconds for a step while it stands
    const float legs    = m_frame.joints[ShinR].y;
    const float tooFar  = std::clamp(0.07f * legs, 0.02f, 0.05f); // Metres off
    const bool  strides = m_speed > 0.05f;
    const float period  = std::min(settings.walkTime, 1.1f * legs / (STANCE * std::max(m_speed, 0.01f)));
    if (strides) m_phase = part(m_phase + dt / period);

    const glm::quat upright = turned(m_yaw);
    const float     reach   = 0.5f * STANCE * period * m_speed;
    for (int i = 0; i < 2; ++i)
    {
        Leg& leg = m_legs[i];
        const glm::vec2 home  = Heading::flat(m_position + upright * rest(i));
        const float     since = part(m_phase - 0.5f * static_cast<float>(i));
        const bool      comes = since < leg.since - 0.5f; // Down, right now
        const float     off   = glm::distance(home, Heading::flat(leg.place));
        leg.since = since;
        if (leg.isDown)
        {
            const bool lifts = strides ? since >= STANCE || off > 0.75f * legs : m_legs[1 - i].isDown && off > tooFar;
            if (!lifts) continue;
            leg.isDown = false;
            leg.from   = leg.place;
            leg.swung  = 0.0f;
            leg.lift   = legs * (strides ? 0.22f : 0.10f); // Kept if it stops halfway
        }
        const float left  = strides ? std::max((1.0f - since) * period, 0.0f) : STEP * (1.0f - leg.swung);
        const bool  lands = strides ? comes || leg.swung > 0.999f : left <= dt;
        leg.swung = lands ? 1.0f : std::min(leg.swung + (1.0f - leg.swung) * dt / std::max(left, dt), 1.0f);
        const glm::vec2 to = home + heading() * (strides ? m_speed * left + reach : 0.0f);
        const glm::vec2 at = lands ? Heading::flat(leg.place) : glm::mix(Heading::flat(leg.from), to, glm::smoothstep(0.0f, 1.0f, leg.swung));
        const float     floor = world.height(at.x, at.y);
        if (lands)
        {
            leg.place.y = floor;
            leg.isDown  = true;
            continue;
        }
        const float line = glm::mix(leg.from.y, world.height(to.x, to.y), leg.swung);
        leg.place = { at.x, std::max(line, floor) + leg.lift * std::sin(glm::pi<float>() * leg.swung), at.y };
    }
}

// -------------------------------------------------------------------------
// In the air
// -------------------------------------------------------------------------

void Bird::leap()
{
    m_wasScared = m_doing == Doing::Fleeing;
    m_flight    = Flight::Leaping;
    m_since     = 0.0f;
    m_hasSpot   = false;
    m_goesOn    = false;
    m_soars     = m_wasScared ? 0.0f : random(0.6f, 1.4f) * settings.soars;
    m_side      = random(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f;
    m_middle    = m_home;
    m_spot      = Heading::flat(m_position);
}

bool Bird::isThreatNear(const glm::vec3& place, float distance, const World& world) const
{
    constexpr float HIGH = 8.0f; // Metres above someone at which it feels safe
    return world.threat && glm::distance(Heading::flat(place), Heading::flat(*world.threat)) < distance && std::abs(place.y - world.threat->y) < HIGH;
}

bool Bird::isSpot(glm::vec2 place, const World& world) const
{
    constexpr float DRY = 0.6f, APART = 0.6f, STEEPEST = 0.35f; // Metres above the sea, metres to each side, metres up per metre
    const float height = world.height(place.x, place.y);
    if (height < world.waterAt(place) + DRY) return false;
    const float east  = world.height(place.x + APART, place.y) - world.height(place.x - APART, place.y);
    const float south = world.height(place.x, place.y + APART) - world.height(place.x, place.y - APART);
    if (std::hypot(east, south) > 2.0f * APART * STEEPEST) return false;
    const glm::vec3 at(place.x, height, place.y);
    if (isThreatNear(at, habits.safe, world)) return false;
    return !world.isClear || world.isClear(at + UP * (settings.radius + 0.1f));
}

bool Bird::chooseSpot(const World& world)
{
    constexpr int TRIES = 12;
    const glm::vec2 here = Heading::flat(m_position);
    const bool      flees = m_wasScared && world.threat;
    const glm::vec2 from  = flees ? here - Heading::flat(*world.threat) : glm::vec2(0.0f);
    const float     away  = yawOf(glm::length(from) > 0.01f ? from : heading());
    for (int i = 0; i < TRIES; ++i)
    {
        // Away from whoever it was, or somewhere around its home. Anywhere will do if that doesn't work
        const float     wide  = flees ? 0.5f + 2.6f * static_cast<float>(i) / TRIES : glm::pi<float>();
        const float     way   = away + random(-wide, wide);
        const glm::vec2 to    = glm::vec2(-std::sin(way), -std::cos(way));
        const glm::vec2 place = flees ? here + to * random(1.0f, 1.7f) * habits.safe : m_home + to * habits.roams * std::sqrt(random(0.0f, 1.0f));
        if (i < TRIES / 2 && world.height(place.x, place.y) > world.seaLevel + habits.highest) continue; // Better by the shore
        if (!isSpot(place, world)) continue;
        m_spot    = place;
        m_hasSpot = true;
        return true;
    }
    return false;
}

glm::vec3 Bird::glideAt(float s) const
{
    // The curve between two places that starts and ends at the right speeds
    const float s2 = s * s, s3 = s2 * s;
    return (2.0f * s3 - 3.0f * s2 + 1.0f) * m_glideFrom + (s3 - 2.0f * s2 + s) * m_takes * m_glideStart
         + (3.0f * s2 - 2.0f * s3) * m_glideTo + (s3 - s2) * m_takes * m_glideEnd;
}

bool Bird::startLanding(const World& world)
{
    const glm::vec2 here = Heading::flat(m_position), way = glm::normalize(m_spot - here);
    m_glideFrom  = m_position;
    m_glideTo    = { m_spot.x, world.height(m_spot.x, m_spot.y), m_spot.y };
    m_glideStart = glm::vec3(heading().x * m_speed, m_rise, heading().y * m_speed);
    m_glideEnd   = glm::vec3(way.x * settings.walkSpeed, -0.5f, way.y * settings.walkSpeed);
    m_takes      = glm::distance(m_glideFrom, m_glideTo) / (0.55f * settings.flySpeed);
    if (!isSpot(m_spot, world)) return false;
    for (float s = 0.2f; s < 0.95f; s += 0.1f)
    {
        const glm::vec3 at = glideAt(s);
        if (at.y < world.height(at.x, at.z) + 0.1f || (world.isClear && !world.isClear(at + UP * (settings.radius + 0.1f)))) return false;
    }
    m_flight = Flight::Landing;
    m_since  = 0.0f;
    return true;
}

void Bird::cruise(const World& world, float dt)
{
    const glm::vec2 here = Heading::flat(m_position);
    if (m_soars > 0.0f) m_soars -= dt;
    if (m_soars <= 0.0f && !m_hasSpot && !chooseSpot(world))
    {
        m_soars  = 5.0f; // Nowhere to go, so it looks from further on
        m_middle = m_wasScared ? here + heading() * settings.circles : m_home;
    }

    // Where to
    glm::vec2 way = heading();
    if (m_soars > 0.0f)
    {
        const glm::vec2 from = here - m_middle;
        const glm::vec2 out  = glm::length(from) > 0.1f ? from : 0.1f * heading();
        const float     far  = glm::length(out);
        const glm::vec2 around = Heading::rotated(out / far, -m_side * glm::half_pi<float>());
        way = glm::normalize(around - out / far * std::clamp(2.5f * (far / settings.circles - 1.0f), -1.5f, 1.5f));
    }
    else if (m_hasSpot)
    {
        const glm::vec2 to  = m_spot - here;
        const float     far = glm::length(to), off = std::abs(wrapped(yawOf(to) - m_yaw));
        const float     above  = std::max(m_position.y - world.height(m_spot.x, m_spot.y), 0.0f);
        const float     begins = std::clamp(2.0f * above + 6.0f, 14.0f, 70.0f); // Metres before it that it starts to go down
        if (far < begins && off < 0.5f && m_since > 2.0f && far > 0.55f * begins)
        {
            if (startLanding(world)) return;
            m_hasSpot = false; // Something is in the way
        }
        if (far < 0.6f * begins && off > 0.5f) m_goesOn = true;
        if (far > 1.3f * begins) m_goesOn = false;
        if (far < 0.55f * begins) m_goesOn = true;
        if (!m_goesOn) way = to / std::max(far, 0.1f);
    }

    // It leans into bends, so it can't turn at once
    constexpr float QUICKEST = 0.95f; // Radians per second
    m_spin = stepTowards(m_spin, std::clamp(1.6f * wrapped(yawOf(way) - m_yaw), -QUICKEST, QUICKEST), 1.8f * dt);
    m_yaw  = wrapped(m_yaw + m_spin * dt);
    m_speed = stepTowards(m_speed, settings.flySpeed, 0.55f * settings.flySpeed * dt);

    // Over whatever comes
    float floor = world.seaLevel;
    for (const float ahead : { 0.0f, 0.8f, 1.8f, 3.0f }) // Seconds
    {
        const glm::vec2 at = here + heading() * (ahead * settings.flySpeed);
        floor = std::max({ floor, world.height(at.x, at.y), world.waterAt(at) });
    }
    float rise = std::clamp(0.7f * (floor + settings.cruises - m_position.y), -2.5f, settings.climbs);

    const glm::vec2 wish  = here + heading() * (m_speed * dt);
    const glm::vec2 there = world.slide ? world.slide(here, wish, dt) : wish;
    if (glm::distance(wish, there) > 0.3f * m_speed * dt) // A tree or a house
    {
        rise    = settings.climbs;
        m_speed = std::max(m_speed - 2.0f * settings.flySpeed * dt, 0.3f * settings.flySpeed);
        m_yaw   = wrapped(m_yaw + m_side * dt);
    }
    m_rise = stepTowards(m_rise, rise, 5.0f * dt);
    m_position = { there.x, m_position.y + m_rise * dt, there.y };
    m_position.y = std::max(m_position.y, std::max(world.height(there.x, there.y), world.waterAt(there)) + 0.05f);
}

void Bird::land(const World& world, float dt)
{
    const float s = std::min(m_since / m_takes, 1.0f);
    const bool  disturbed = s < 0.8f && (isThreatNear(m_glideTo, habits.scares, world) || isThreatNear(m_position, habits.scares, world));
    if (disturbed)
    {
        m_flight    = Flight::Cruising; // Up again, and somewhere else
        m_since     = 0.0f;
        m_hasSpot   = false;
        m_wasScared = true;
        return;
    }
    const glm::vec3 was = m_position;
    m_position = glideAt(s);
    const float floor = world.height(m_position.x, m_position.z);
    m_position.y = std::max(m_position.y, floor + 0.02f);
    const glm::vec2 went = Heading::flat(m_position - was);
    m_speed = glm::length(went) / dt;
    m_rise  = (m_position.y - was.y) / dt;
    if (m_speed > 0.1f)
    {
        const float turn = std::clamp(wrapped(yawOf(went) - m_yaw), -2.5f * dt, 2.5f * dt);
        m_yaw  = wrapped(m_yaw + turn);
        m_spin += (turn / dt - m_spin) * share(5.0f, dt);
    }
    if (s >= 1.0f) touchDown(world);
}

void Bird::touchDown(const World& world)
{
    m_flight = Flight::Grounded;
    m_speed  = std::min(m_speed, settings.walkSpeed);
    m_position.y = world.height(m_position.x, m_position.z);
    m_ground = m_position.y;
    m_spin   = 0.0f;
    m_phase  = 0.0f;
    m_stays  = random(0.5f, 1.5f) * settings.stays;
    if (m_wasScared) m_home = Heading::flat(m_position);
    m_doing  = m_wasScared ? Doing::Watching : Doing::Resting;
    m_wait   = random(3.0f, 6.0f);
    for (int i = 0; i < 2; ++i)
    {
        Leg& leg = m_legs[i];
        const glm::vec3 at = m_position + turned(m_yaw) * leg.hangs;
        leg.place  = { at.x, world.height(at.x, at.z), at.z };
        leg.isDown = true;
        leg.since  = part(m_phase - 0.5f * static_cast<float>(i));
    }
}

// -------------------------------------------------------------------------

void Bird::advance(const World& world, float dt)
{
    m_age   += dt;
    m_since += dt;
    if (m_flight == Flight::Grounded)
    {
        m_arrives = 0.6f;
        think(world, dt);
        m_stays -= dt;
        if (m_doing == Doing::Fleeing || (m_stays <= 0.0f && (m_doing == Doing::Resting || m_doing == Doing::Grazing))) leap();
    }
    switch (m_flight)
    {
    case Flight::Grounded:
    case Flight::Leaping:
        if (m_flight == Flight::Leaping) m_speed = stepTowards(m_speed, 0.0f, 3.0f * dt);
        else walk(world, dt);
        step(world, dt);
        m_position.y = world.height(m_position.x, m_position.z);
        if (m_flight == Flight::Leaping && m_since > LEAP)
        {
            m_flight = Flight::Cruising;
            m_since  = 0.0f;
            m_rise   = settings.climbs;
            m_speed  = 0.2f * settings.flySpeed;
            for (int i = 0; i < 2; ++i)
            {
                m_legs[i].hangs  = glm::inverse(turned(m_yaw)) * (m_legs[i].place - m_position);
                m_legs[i].isDown = false;
            }
        }
        break;
    case Flight::Cruising: cruise(world, dt); break;
    case Flight::Landing:  land(world, dt); break;
    }
    if (m_flight != Flight::Grounded)
        m_doing = m_wasScared && isThreatNear(m_position, habits.safe, world) ? Doing::Fleeing : Doing::Flying;
}

void Bird::update(const World& world, float dt)
{
    // In steps short enough for the feet to come down in the right places
    constexpr float LONGEST = 1.0f / 50.0f;
    const int steps = std::max(static_cast<int>(std::ceil(dt / LONGEST)), 1);
    for (int i = 0; i < steps; ++i) advance(world, dt / static_cast<float>(steps));
    pose(world, dt);
}

// -------------------------------------------------------------------------
// What that looks like
// -------------------------------------------------------------------------

void Bird::pose(const World& world, float dt)
{
    const auto& joints = m_frame.joints;
    const bool  flies  = isAirborne(), stands = m_flight == Flight::Grounded && m_speed < 0.05f;
    const float above  = flies ? m_position.y - world.height(m_position.x, m_position.z) : 0.0f;
    const float left   = m_flight == Flight::Landing ? std::max(m_takes - m_since, 0.0f) : 1.0e3f; // Seconds until it lands

    // How it holds itself
    m_open   = stepTowards(m_open, m_flight == Flight::Grounded ? 0.0f : 1.0f, (m_flight == Flight::Grounded ? 1.9f : 3.6f) * dt);
    m_crouch = stepTowards(m_crouch, m_flight == Flight::Leaping && m_since < 0.6f * LEAP ? 1.0f : 0.0f, 6.0f * dt);
    m_air   += ((flies ? 1.0f : 0.0f) - m_air) * share(flies ? 3.5f : 7.0f, dt);
    m_flare += ((left < 1.3f ? 1.0f : 0.0f) - m_flare) * share(4.0f, dt);
    // Not once its feet reach for the ground, or its knees would shake
    m_bounce += ((m_flight == Flight::Grounded || left < 1.6f ? 0.0f : 1.0f) - m_bounce) * share(6.0f, dt);
    m_grazes += ((m_doing == Doing::Grazing && stands ? 1.0f : 0.0f) - m_grazes) * share(2.0f, dt);
    m_alert  += ((m_doing == Doing::Watching ? 1.0f : 0.0f) - m_alert) * share(4.0f, dt);

    // It beats its wings to climb and to brake, and in between now and then
    float effort = 0.0f;
    if (m_flight == Flight::Cruising)
    {
        const float  lazy = 0.5f + 0.5f * std::sin(0.9f * m_age); // Goes up and down in 7 seconds
        const bool works = m_since < 2.5f || m_rise > 0.45f * settings.climbs || lazy > std::pow(settings.glides, 0.7f);
        effort = m_since < 2.5f ? 1.0f : works ? 0.65f : 0.0f;
    }
    else if (left < 1.5f) effort = 0.85f;
    m_effort += (effort - m_effort) * share(effort > m_effort ? 6.0f : 3.0f, dt);
    if (m_flight != Flight::Grounded) m_beat = part(m_beat + dt / (settings.flapTime * (1.25f - 0.25f * m_effort)));

    const float climb = std::atan2(m_rise, std::max(m_speed, 2.0f));
    const float pitch = flies ? std::clamp(0.5f * climb, -0.3f, 0.5f) + 0.55f * m_flare : 0.0f;
    m_pitch += (pitch - m_pitch) * share(5.0f, dt);
    m_bank  += ((flies ? std::clamp(0.85f * m_spin * m_speed / settings.flySpeed, -0.75f, 0.75f) : 0.0f) - m_bank) * share(5.0f, dt);

    float look = 0.0f;
    if (m_doing == Doing::Watching && world.threat)
        look = std::clamp(wrapped(yawOf(Heading::flat(*world.threat) - Heading::flat(m_position)) - m_yaw), -1.6f, 1.6f);
    else if (m_doing == Doing::Resting) look = 0.9f * std::sin(m_age * 0.55f) * glm::smoothstep(0.0f, 0.5f, std::sin(m_age * 0.23f));
    m_look = stepTowards(m_look, look * (1.0f - m_grazes), 4.0f * dt);

    if (flies) m_ground = m_position.y;
    else       m_ground += (m_position.y - m_ground) * share(14.0f, dt);

    // Everything faces north at first, with its feet at 0
    const glm::quat upright = turned(m_yaw), toLocal = glm::inverse(upright);
    const glm::vec3 origin(m_position.x, m_ground, m_position.z);
    const float legs   = joints[ShinR].y;
    const float walks  = m_flight == Flight::Grounded ? std::min(m_speed / settings.walkSpeed, 1.0f) : 0.0f;
    const float down   = std::cos(glm::two_pi<float>() * m_beat); // The wings are highest at 0
    const float bob    = 0.02f * legs * walks * wave(2.0f * m_phase, 0.30f) + 0.002f * std::sin(m_age * 2.0f)
                       - 0.045f * settings.height * m_effort * down * m_air * m_bounce;
    const float nose   = glm::mix(settings.upright - settings.bows * m_grazes - 0.25f * m_crouch, m_pitch, m_air);
    const float roll   = m_bank + settings.waddles * walks * wave(m_phase, 0.31f);
    const glm::quat body = glm::angleAxis(roll, -AHEAD) * noseUp(nose);
    const glm::vec3 hip(0.0f, joints[ShinR].y, joints[ShinR].z);

    // Feet first, as the body goes down if a leg is too short
    const float upper = joints[ShinR].y - joints[ShankR].y, lower = joints[ShankR].y - joints[ToesR].y, ankle = joints[ToesR].y;
    float missing = 0.0f;
    std::array<glm::vec3, 2> heels;
    // The toes pivot where they touch, a bit ahead of the ankle
    const glm::vec3 ball = AHEAD * (0.042f * settings.height);
    const auto heelOver = [&](float slope) { return ball - noseUp(slope) * (ball - UP * ankle); }; ///< From where the foot touches
    for (int i = 0; i < 2; ++i)
    {
        Leg& leg = m_legs[i];
        const float side = i == 0 ? -1.0f : 1.0f;
        float slope;
        if (flies)
        {
            // Trailing behind or tucked in, and reaching for the ground before it lands
            const float reaches = std::max(glm::smoothstep(1.4f, 0.5f, left), 1.0f - glm::smoothstep(0.0f, 0.5f, m_since + (m_flight == Flight::Landing ? 1.0f : 0.0f)));
            const float length  = upper + lower;
            glm::vec3 away = settings.tucks ? glm::vec3(0.0f, -0.42f, 0.38f) : glm::vec3(0.0f, -0.16f, 1.0f);
            away = hip + UP * (hipHeight() - hip.y) + noseUp(m_pitch) * (away * length) - heelOver(settings.tucks ? TUCKED : TRAILING);
            away.x = side * m_frame.toe.x * 0.75f;
            const glm::vec3 under = rest(i) + AHEAD * (0.45f * length * glm::smoothstep(0.0f, 0.6f, std::min(left, 1.0f)) * m_flare);
            leg.hangs += (glm::mix(away, under, reaches) - leg.hangs) * share(glm::mix(6.0f, 14.0f, reaches), dt);
            leg.hangs.y = std::max(leg.hangs.y, -above); // Not into the ground
            leg.place   = origin + upright * leg.hangs;
            slope = glm::mix(settings.tucks ? TUCKED : TRAILING, 0.25f * m_flare, reaches);
        }
        else slope = leg.isDown ? 0.0f : -1.1f * std::sin(glm::pi<float>() * std::pow(leg.swung, 0.7f)) * (stands ? 0.5f : 1.0f);
        const glm::vec3 foot = toLocal * (leg.place - origin);
        const float behind = flies ? 0.0f : foot.z - rest(i).z;
        if (leg.isDown && !flies) slope -= std::max(1.3f * (behind / legs - 0.15f), 0.0f); // Rolls off over its toes
        leg.slope += (slope - leg.slope) * share(flies ? 8.0f : 25.0f, dt);
        heels[i] = foot + heelOver(leg.slope);

        const float bears = flies ? 0.0f : leg.isDown ? 1.0f : glm::smoothstep(0.6f, 1.0f, leg.swung);
        const glm::vec3 knee = hip + body * glm::vec3(side * joints[ShinR].x, 0.0f, 0.0f) + UP * (hipHeight() - hip.y + bob);
        const float longest = 0.995f * (upper + lower);
        const float along   = glm::length(glm::vec2(knee.x - heels[i].x, knee.z - heels[i].z));
        missing = std::max(missing, bears * (knee.y - heels[i].y - std::sqrt(std::max(longest * longest - along * along, 0.0f))));
    }
    m_drop = std::clamp(std::max(std::min(missing, m_drop + 2.0f * legs * dt), m_drop * (1.0f - share(5.0f, dt))), 0.0f, 0.5f * legs);
    const glm::vec3 middle = hip + UP * (hipHeight() - hip.y + bob - m_drop - 0.35f * legs * m_crouch);
    const auto on = [&](const glm::vec3& point) { return middle + body * (point - hip); };

    std::array<Joint, PART_COUNT> local;
    local[Body] = { on(joints[Body]), body };
    const float tail = 0.35f * settings.upright * (1.0f - m_air) - 0.35f * m_flare + 0.05f * std::sin(m_age * 1.7f) * (1.0f - m_air);
    local[Tail] = { on(joints[Tail]), body * noseUp(tail) };

    // The neck reaches for where the head should be: up, down to the ground, or ahead when it flies
    const float neckLow = glm::length(joints[NeckTop] - joints[NeckLow]), neckTop = glm::length(joints[Head] - joints[NeckTop]), neck = neckLow + neckTop;
    const glm::vec3 base = on(joints[NeckLow]);
    float bobbing = 0.0f;
    if (settings.bobs > 0.0f && walks > 0.0f)
    {
        const float pace = part(2.0f * m_phase + 0.2f); // The head stands still for most of a step
        bobbing = settings.bobs * walks * neck * 0.30f * (pace < 0.7f ? 0.5f - pace / 0.7f : glm::smoothstep(0.7f, 1.0f, pace) - 0.5f);
    }
    const float stretch = glm::mix(settings.neckUp, 0.985f, m_alert);
    const glm::vec3 up   = neck * stretch * glm::normalize(glm::vec3(0.0f, 1.0f, -0.22f + 0.12f * m_alert)) + AHEAD * bobbing;
    const float pecks    = m_grazes * std::max(std::sin(m_age * 2.6f) * std::sin(m_age * 0.7f), 0.0f);
    const glm::vec3 low  = neck * (0.93f - 0.10f * pecks) * glm::normalize(glm::vec3(0.0f, -1.0f, -0.55f));
    const glm::vec3 far  = noseUp(0.6f * nose + 0.06f + 0.5f * m_flare) * (AHEAD * 0.985f * neck);
    // By angle, so that it goes round instead of through itself
    const auto slopeOf = [](const glm::vec3& v) { return std::atan2(v.y, -v.z); };
    const float reachesTo = glm::mix(glm::mix(slopeOf(up), slopeOf(low), m_grazes), slopeOf(far), m_air);
    const float reachesOf = glm::mix(glm::mix(glm::length(up), glm::length(low), m_grazes), glm::length(far), m_air);
    const auto [bend, end] = neckTo(neckLow, neckTop, noseUp(reachesTo) * (AHEAD * reachesOf));
    const glm::quat aside = turned(0.45f * m_look);
    local[NeckLow] = { base, aside * noseUp(slopeOf(bend)) };
    local[NeckTop] = { base + aside * bend, aside * noseUp(slopeOf(end - bend)) };
    const float face = glm::mix(-settings.headDown * m_grazes, 0.25f * m_pitch - 0.10f, m_air);
    local[Head]    = { base + aside * end, glm::angleAxis(0.35f * m_bank, -AHEAD) * turned(m_look) * noseUp(face) };

    // The right wing, and the left one like it. Closed, it lies along the side with its feathers over the back
    const float     roof = 1.08f; // Radians
    const glm::vec3 span = glm::normalize(glm::vec3(-0.10f, -0.06f, 0.993f));
    glm::vec3 chord(-std::cos(roof), std::sin(roof), 0.0f);
    chord = glm::normalize(chord - span * glm::dot(chord, span));
    const glm::quat closed = glm::quat_cast(glm::mat3(span, glm::cross(chord, span), chord));
    const float opens  = glm::smoothstep(0.0f, 1.0f, m_open), raised = m_flight == Flight::Leaping ? 1.0f : 0.0f;
    const float strong = settings.flaps * m_effort;
    const float beat   = strong * (down + 0.10f) + 0.07f * m_air + 0.55f * raised * opens;
    const float trails = strong * 0.75f * std::cos(glm::two_pi<float>() * (m_beat - 0.17f)) - 0.35f * strong * std::max(down, 0.0f) + 0.10f * (1.0f - m_effort);
    const float rowing = strong * 0.30f * std::sin(glm::two_pi<float>() * m_beat);
    const float lifts  = std::max(std::sin(-glm::two_pi<float>() * m_beat), 0.0f) * m_effort; // On the way up the hand folds a little
    const glm::quat open = glm::angleAxis(beat, -AHEAD) * turned(rowing + 0.25f * m_flare) * noseUp(0.10f * m_effort * std::sin(glm::two_pi<float>() * m_beat) + 0.25f * m_flare);
    const glm::quat wing = glm::slerp(closed, open, opens);
    const glm::vec3 shoulder = joints[WingR] + (1.0f - opens) * glm::vec3(0.45f * settings.drops, -settings.drops, 0.0f);
    const float     hand  = glm::mix(settings.folded, 1.0f, opens);
    const float     inner = glm::mix(0.5f + 0.5f * settings.folded, 1.0f, opens);
    const glm::vec3 wrist = shoulder + wing * (inner * (joints[FanCR] - joints[WingR]));
    // Closed, the fans lie on each other
    constexpr std::array<float, 3> FANS{ 1.00f, 0.50f, 0.06f };
    for (int side = 0; side < 2; ++side)
    {
        const auto place = [&](const glm::vec3& at, const glm::quat& turn, float scale)
        {
            return Joint{ on(side == 0 ? glm::vec3(-at.x, at.y, at.z) : at), body * (side == 0 ? mirrored(turn) : turn), scale };
        };
        local[WingL + side] = place(shoulder, wing, inner);
        for (int fan = 0; fan < 3; ++fan)
        {
            const float     shut  = FANS[fan] * (1.0f - opens) - 0.22f * lifts * opens;
            const glm::vec3 apart = wing * UP * (-0.010f * static_cast<float>(2 - fan) * (1.0f - opens)); // Or they would flicker
            local[FanAL + 2 * fan + side] = place(wrist + apart, wing * glm::angleAxis(trails * opens, -AHEAD) * turned(shut), hand);
        }
    }

    for (int i = 0; i < 2; ++i)
    {
        const glm::vec3 knee = on({ (i == 0 ? -1.0f : 1.0f) * joints[ShinR].x, joints[ShinR].y, joints[ShinR].z });
        const auto [heel, end] = bent(upper, lower, knee, heels[i], false);
        local[ShinL + i]  = { knee, aimed(-UP, heel - knee) };
        local[ShankL + i] = { heel, aimed(-UP, end - heel) };
        local[ToesL + i]  = { end, noseUp(m_legs[i].slope) };
    }
    for (int part = 0; part < PART_COUNT; ++part)
        m_joints[part] = { origin + upright * local[part].position, upright * local[part].rotation, local[part].scale };
}
