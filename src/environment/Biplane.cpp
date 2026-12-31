#include "environment/Biplane.h"
#include "environment/Heading.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

const glm::vec3 UP(0.0f, 1.0f, 0.0f), RIGHT(1.0f, 0.0f, 0.0f), BACK(0.0f, 0.0f, 1.0f);
const glm::vec3 CENTRE(0.0f, 1.0f, -0.1f);  // Of its mass, in the model
constexpr float TAIL_DOWN = 0.16f;          // Radians its nose points up when it stands on its tail wheel
constexpr float STANDING  = 0.89f;          // Metres from the ground up to its centre then

float share(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }
float wrapped(float angle) { return std::remainder(angle, glm::two_pi<float>()); }

/// Eases a rate towards what brings an angle to its goal.
void chase(float& rate, float left, float eagerness, float fastest, float response, float dt)
{
    rate += (std::clamp(left * eagerness, -fastest, fastest) - rate) * share(response, dt);
}

} // namespace

Biplane::Frame Biplane::Frame::of(const Model& model)
{
    Frame frame{};
    for (const ModelNode& node : model.nodes())
    {
        if (node.name == "Propeller")   frame.propeller   = node.origin;
        if (node.name == "Rudder")      frame.rudder      = node.origin;
        if (node.name == "Elevator")    frame.elevator    = node.origin;
        if (node.name == "AileronTopL") frame.ailerons[0] = node.origin;
        if (node.name == "AileronTopR") frame.ailerons[1] = node.origin;
        if (node.name == "AileronLowL") frame.ailerons[2] = node.origin;
        if (node.name == "AileronLowR") frame.ailerons[3] = node.origin;
        if (node.name == "WheelL")      frame.wheels[0]   = node.origin;
        if (node.name == "WheelR")      frame.wheels[1]   = node.origin;
        if (node.name == "TailWheel")   frame.tailWheel   = node.origin;
        if (node.name == "Stick")       frame.stick       = node.origin;
        if (node.name == "seat")        frame.seat        = node.origin;
    }
    return frame;
}

Biplane::Biplane(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world)
    : Vehicle({ .radius = 0.8f, .height = 2.1f, .reach = { 0.75f, 1.9f }, .seat = frame.seat,
                .eyes = { 0.0f, 1.80f, 0.10f }, .lamp = { 0.0f, 0.75f, -1.9f }, .turnsToLook = true, .shovesOrbs = true,
                .flies = true, .door = 1.15f,
                .grip = { frame.seat + glm::vec3(0.030f, 0.40f, -0.545f), { 0.0f, 0.1f, -0.8f }, "Stick" } }),
      m_frame(frame)
{
    m_yaw    = std::atan2(-heading.x, -heading.y);
    m_pitch  = TAIL_DOWN;
    m_centre = glm::dvec3(place.x, world.height(place.x, place.z) + STANDING, place.z);
    for (int i = 0; i < 240 && !m_isResting; ++i) update({ .facing = heading, .stop = true }, world, 1.0f / 60.0f);
}

glm::quat Biplane::turned() const
{
    return glm::angleAxis(m_yaw, UP) * glm::angleAxis(m_pitch, RIGHT) * glm::angleAxis(-m_roll, BACK);
}

// Does not swing about when it rolls
glm::vec3 Biplane::position() const { return glm::vec3(m_centre) - UP * STANDING; }
glm::vec2 Biplane::heading()  const { return { -std::sin(m_yaw), -std::cos(m_yaw) }; }
Vehicle::Joint Biplane::body() const
{
    const glm::quat rotation = turned();
    return { glm::vec3(m_centre - glm::dvec3(rotation * CENTRE)), rotation };
}

bool Biplane::isResting() const
{
    constexpr float DRIFTING = 1.0f; // Metres per second
    return m_isAfloat ? glm::length(Heading::flat(m_velocity)) < DRIFTING : m_isResting;
}

bool Biplane::canLeave() const
{
    constexpr float DRIFTING = 0.8f, SLOW = 0.3f; // Metres per second
    return !isInAir() && glm::length(Heading::flat(m_velocity)) < (m_isAfloat ? DRIFTING : SLOW);
}

void Biplane::bump(const glm::vec3& shift, const glm::vec3& change)
{
    m_centre   += glm::dvec3(shift);
    m_velocity += change;
    m_isResting = false;
}

void Biplane::update(const Wish& wish, const World& world, float dt)
{
    constexpr float LONGEST_FRAME = 0.1f, STEP = 1.0f / 120.0f;
    dt = std::min(dt, LONGEST_FRAME);
    m_steered = 0.0f;
    m_stirs.clear();

    // Left alone, it stays exactly where it is
    const bool isAsked = !wish.stop && wish.way.y != 0.0f;
    if (!m_isResting || isAsked)
    {
        m_isResting = false;
        const int   count = std::max(static_cast<int>(std::ceil(dt / STEP - 0.01f)), 1);
        const float part  = dt / static_cast<float>(count);
        for (int i = 0; i < count; ++i)
        {
            const glm::dvec3 before = m_centre;
            step(wish, world, part);
            if (world.slide) keepOut(world, before, part);
        }
    }

    // What the pilot does with the stick and the pedals
    const float busy = m_isResting && wish.stop ? 0.0f : 1.0f;
    m_ailerons += (std::clamp((wish.way.x + wish.stick.x) * busy + 0.6f * m_rolling, -1.0f, 1.0f) - m_ailerons) * share(10.0f, dt);
    m_elevator += (std::clamp(1.4f * m_pitching * busy, -1.0f, 1.0f) - m_elevator) * share(8.0f, dt);
    m_rudder   += (std::clamp(-1.2f * m_yawing + (isInAir() ? 0.0f : 0.8f * (wish.way.x + wish.stick.x) * busy) + wish.rudder * busy, -1.0f, 1.0f) - m_rudder) * share(8.0f, dt);

    // Slow enough to be seen turning on every screen
    constexpr float FASTEST = 44.0f, IDLING = 14.0f; // Radians per second
    const bool  isRunning = !wish.stop || m_throttle > 0.02f;
    m_turned = wrapped(m_turned + (isRunning ? glm::mix(IDLING, FASTEST, m_throttle) : 0.0f) * dt);
    if (m_isDown) m_rolled = wrapped(m_rolled + glm::dot(m_velocity, nose()) / std::max(m_frame.wheels[0].y, 0.1f) * dt);
    sound(wish, dt);
}

void Biplane::step(const Wish& wish, const World& world, float dt)
{
    const float x = static_cast<float>(m_centre.x), z = static_cast<float>(m_centre.z);

    // 1. The throttle stays where it is put
    constexpr float OPENING = 0.8f, CLOSING = 0.9f; // Per second
    if (wish.stop) m_throttle -= 1.5f * CLOSING * dt;
    else           m_throttle += (wish.way.y > 0.0f ? OPENING : wish.way.y < 0.0f ? -CLOSING : 0.0f) * dt;
    m_throttle = std::clamp(m_throttle, 0.0f, 1.0f);
    if (m_isAfloat) m_throttle = std::min(m_throttle, 0.25f); // The water is in the way of more

    // 2. Its attitude, in the air or along the ground
    const glm::vec3 normal = world.normal(x, z);
    const glm::vec2 way    = heading(), right(-way.y, way.x);
    const glm::vec2 level(normal.x, normal.z);
    const float     slope = m_isDown && !m_isAfloat ? std::atan2(-glm::dot(level, way), normal.y) : 0.0f;
    const float     tilt  = m_isDown && !m_isAfloat ? std::atan2(glm::dot(level, right), normal.y) : 0.0f;
    turn(wish, slope, tilt, dt);

    // 3. The propeller, the drag and gravity. The wings carry it, but climbing always costs speed
    const glm::vec3 ahead = nose();
    const float     pace  = glm::dot(m_velocity, ahead);
    m_lift = glm::smoothstep(0.4f * settings.stall, 1.15f * settings.stall, pace);
    const float     speed = glm::length(m_velocity);
    const float     drag  = settings.push / (settings.topSpeed * settings.topSpeed);
    const glm::vec3 gravity(0.0f, -settings.gravity, 0.0f);
    const glm::vec3 along = ahead * glm::dot(gravity, ahead);
    // Once it has touched down with the brakes on, it stays down
    constexpr float LANDED = 0.8f, SPOILED = 0.3f; // Seconds, share of the lift that is left
    const bool  settles = (wish.stop || wish.way.y < 0.0f) && m_sinceGround < LANDED;
    const float carried = m_lift * (settles ? SPOILED : 1.0f);
    glm::vec3 force = along + (gravity - along) * (1.0f - carried) - m_velocity * (drag * speed + 0.05f * (1.0f - m_throttle));
    if (!m_isAfloat) force += ahead * settings.push * m_throttle;
    if (m_isDown) force += (gravity - along) * carried * 0.4f; // Sits on its wheels until it is told to go up
    m_velocity += force * dt;

    // 4. It goes where its nose points, at the same speed
    constexpr float KEEL = 4.5f, KEPT = 0.9f; // Per second, share of the speed
    const float     before = glm::length(m_velocity);
    const glm::vec3 aside  = m_velocity - ahead * glm::dot(m_velocity, ahead);
    m_velocity -= aside * share(KEEL * m_lift, dt);
    const float after = glm::length(m_velocity);
    if (after > 0.1f) m_velocity *= glm::mix(1.0f, before / after, KEPT * m_lift);

    m_centre += glm::dvec3(m_velocity) * static_cast<double>(dt);

    // 5. What it touches
    m_shaken      = std::max(m_shaken - dt, 0.0f);
    m_sinceGround += dt;
    m_isDown       = false;
    touchGround(wish, world, dt);
    touchWater(wish, world, dt);

    // At rest once it has hardly moved for a moment
    constexpr float SLOW = 0.12f, CALM = 0.05f, WAIT = 0.35f; // Metres, radians per second, seconds
    const bool isStill = m_isDown && !m_isAfloat && glm::length(m_velocity) < SLOW && m_throttle <= 0.0f && wish.way.y == 0.0f
                         && std::abs(m_pitching) < CALM && std::abs(m_rolling) < CALM;
    m_still = isStill ? m_still + dt : 0.0f;
    if (m_still > WAIT)
    {
        m_isResting = true;
        m_velocity  = glm::vec3(0.0f);
        m_yawing = m_pitching = m_rolling = m_ruddering = 0.0f;
    }
}

void Biplane::turn(const Wish& wish, float slope, float tilt, float dt)
{
    const float pace = glm::dot(m_velocity, nose());
    const float left = wish.byHand ? 0.0f : -Heading::angleTo(heading(), wish.facing); // Counter-clockwise, as the yaw

    if (m_isDown || m_isAfloat)
    {
        m_ruddering = 0.0f;
        const float steers = std::clamp(wish.way.x + wish.stick.x + wish.rudder, -1.0f, 1.0f);
        constexpr float PULLED = 0.5f; // Radians
        const float aim = wish.byHand ? PULLED * wish.stick.y : wish.aim;
        // The keys turn it, and so does looking somewhere, but only while it moves
        constexpr float TAXIING = 0.9f, FULL = 3.0f; // Radians per second, metres per second
        const float moving = std::clamp(pace / FULL, -1.0f, 1.0f) * (m_isAfloat ? 0.7f : 1.0f);
        const float fast   = 1.0f / (1.0f + std::max(pace - FULL, 0.0f) * 0.08f);
        const float keys   = wish.stop ? 0.0f : -steers * TAXIING * moving * fast;
        const float looks  = wish.stop ? 0.0f : std::clamp(1.5f * left, -TAXIING, TAXIING) * std::abs(moving) * fast;
        m_yawing += (keys + looks - m_yawing) * share(8.0f, dt);
        m_steered += -keys * dt;

        // Runs on its tail wheel first, then level, and then it takes off
        const bool leaves = !m_isAfloat && !wish.stop && m_throttle > 0.5f && pace > settings.takeOff;
        constexpr float CLIMBING = 0.16f, LEVEL = 0.03f, HIGHEST = 0.5f;
        float goal = slope + glm::mix(TAIL_DOWN, LEVEL, glm::smoothstep(5.0f, 10.0f, pace) * m_throttle);
        if (leaves) goal = std::clamp(std::max(aim, slope + CLIMBING), slope + CLIMBING, slope + HIGHEST);
        if (m_isAfloat) goal = 0.02f;
        chase(m_pitching, goal - m_pitch, 5.0f, 2.5f, 14.0f, dt);
        chase(m_rolling, wrapped(tilt - m_roll), 6.0f, 4.0f, 16.0f, dt);
        m_sinceRolled = 10.0f;
    }
    else if (wish.byHand && !wish.stop)
    {
        turnByHand(wish, dt);
        return;
    }
    else
    {
        const float hold = 0.25f + 0.75f * m_lift;
        const float shaken = m_shaken > 0.0f ? 0.3f : 1.0f;
        chase(m_yawing, left, 1.4f, settings.turning * hold * shaken, 5.0f, dt);

        // To where the pilot looks. Just off the ground it climbs a little first, and without speed the nose drops
        constexpr float FALLING = -0.55f, AWAY = 1.3f, CLIMBING = 0.14f, STEEPEST = 1.1f;
        float goal = std::abs(wish.aim) < 0.04f || wish.stop ? 0.0f : std::clamp(wish.aim, -STEEPEST, STEEPEST);
        if (wish.stop) goal = -0.12f;
        else if (m_sinceGround < AWAY && m_throttle > 0.5f && wish.aim > -0.1f) goal = std::max(goal, CLIMBING);
        goal = std::min(goal, (settings.ceiling - static_cast<float>(m_centre.y)) * 0.02f);
        goal = glm::mix(FALLING, goal, glm::smoothstep(0.05f, 0.8f, m_lift));
        chase(m_pitching, goal - m_pitch, 2.4f, settings.pitching * shaken, 6.0f, dt);

        // Leans into its turns. A key rolls it all the way round, and it stays like that for a moment
        constexpr float PATIENCE = 0.8f; // Seconds
        const bool isRolled = !wish.stop && wish.way.x != 0.0f;
        m_sinceRolled = isRolled ? 0.0f : m_sinceRolled + dt;
        if (isRolled) m_rolling += (wish.way.x * settings.rolling * hold - m_rolling) * share(7.0f, dt);
        else if (m_sinceRolled < PATIENCE) m_rolling *= std::exp(-7.0f * dt);
        else
        {
            const float lean = -std::clamp(1.5f * left, -1.0f, 1.0f) * settings.bank * m_lift;
            chase(m_rolling, wrapped(lean - m_roll), 3.0f, 2.6f, 9.0f, dt);
        }
    }

    m_yaw   = wrapped(m_yaw + m_yawing * dt);
    const float steepest = std::max(1.4f, std::abs(m_pitch)); // By hand it may have gone further
    m_pitch = std::clamp(m_pitch + m_pitching * dt, -steepest, steepest);
    m_roll  = wrapped(m_roll + m_rolling * dt);
}

void Biplane::turnByHand(const Wish& wish, float dt)
{
    glm::quat rotation = turned();
    const glm::vec3 ahead = nose(), right = rotation * RIGHT, up = rotation * UP;
    const float hold   = 0.25f + 0.75f * m_lift;
    const float shaken = m_shaken > 0.0f ? 0.3f : 1.0f;
    const float rolls  = std::clamp(wish.stick.x + wish.way.x, -1.0f, 1.0f), pulls = wish.stick.y;

    // 1. The stick rolls it and pulls its nose up. Let go, the wings slowly come level again, unless it is upside down.
    // Whoever pulls means to stay in the turn. The nose stays where it was put
    constexpr float PATIENCE = 0.8f, UPRIGHT = -0.15f, LEVELLING = 0.9f, SLOWLY = 0.6f; // Seconds, height of its up direction, per second, radians per second
    constexpr float NEARLY = 0.1f, AWAY = 1.3f, CLIMBING = 0.14f;                       // Radians, seconds, radians
    const bool isBusy = rolls != 0.0f || std::abs(pulls) > 0.1f;
    m_sinceRolled = isBusy ? 0.0f : m_sinceRolled + dt;
    const float level = m_sinceRolled > PATIENCE && up.y > UPRIGHT ? std::clamp(-LEVELLING * m_roll, -SLOWLY, SLOWLY) : 0.0f;
    m_rolling += ((rolls != 0.0f ? rolls * settings.rolling * hold * shaken : level) - m_rolling) * share(7.0f, dt);

    float raises = pulls * settings.looping * hold * shaken;
    if (pulls == 0.0f && up.y > 0.5f)
    {
        if (m_sinceGround < AWAY && m_throttle > 0.5f) raises = std::max(2.4f * (CLIMBING - m_pitch), 0.0f); // Just off the ground
        else if (std::abs(m_pitch) < NEARLY)           raises = -m_pitch;
    }
    m_pitching += (raises - m_pitching) * share(7.0f, dt);

    // 2. A bank pulls it round, and the rudder turns it flat
    m_yawing    += (right.y * settings.banking * hold * shaken - m_yawing) * share(5.0f, dt);
    m_ruddering += (wish.rudder * settings.ruddering * hold * shaken - m_ruddering) * share(6.0f, dt);

    // 3. Without speed the nose drops, and at the ceiling it comes down to level
    constexpr float FALLING = -0.55f, DROPPING = 1.3f, THIN = 25.0f; // Radians, radians per second, metres
    const float weak = 1.0f - glm::smoothstep(0.05f, 0.8f, m_lift);
    const float high = glm::smoothstep(settings.ceiling - THIN, settings.ceiling, static_cast<float>(m_centre.y));
    const float over = std::max(weak * std::clamp(m_pitch - FALLING, 0.0f, 1.0f) * DROPPING, high * std::clamp(3.0f * m_pitch, 0.0f, 1.0f) * 1.5f * settings.looping);
    const glm::vec3 sideways = glm::cross(ahead, -UP);
    const glm::vec3 axis   = glm::length(sideways) > 0.05f ? glm::normalize(sideways) : right * (up.y < 0.0f ? 1.0f : -1.0f);

    rotation = glm::angleAxis(m_yawing * dt, UP) * glm::angleAxis(over * dt, axis) * rotation
             * glm::angleAxis(m_pitching * dt, RIGHT) * glm::angleAxis(-m_rolling * dt, BACK) * glm::angleAxis(-m_ruddering * dt, UP);

    // 4. As the angles that everything else uses. Straight up, any heading will do, so it keeps the last one
    const glm::vec3 nose  = glm::normalize(rotation) * glm::vec3(0.0f, 0.0f, -1.0f);
    const float     flat  = std::hypot(nose.x, nose.z);
    m_pitch = std::atan2(nose.y, flat);
    if (flat > 0.001f) m_yaw = std::atan2(-nose.x, -nose.z);
    const glm::quat left = glm::inverse(glm::angleAxis(m_yaw, UP) * glm::angleAxis(m_pitch, RIGHT)) * glm::normalize(rotation);
    m_roll = wrapped(-2.0f * std::atan2(left.z, left.w));
}

void Biplane::touchGround(const Wish& wish, const World& world, float dt)
{
    const glm::quat rotation = turned();
    const auto depthOf = [&](const glm::vec3& point, glm::vec3& normal)
    {
        const glm::dvec3 place = m_centre + glm::dvec3(rotation * (point - CENTRE));
        const float x = static_cast<float>(place.x), z = static_cast<float>(place.z);
        normal = world.normal(x, z);
        return (world.height(x, z) - static_cast<float>(place.y)) * normal.y;
    };

    // 1. Its wheels are sprung, and a hard landing makes it hop
    const bool isUpright = (rotation * UP).y > 0.5f;
    for (const glm::vec3& hub : m_frame.wheels)
    {
        glm::vec3   normal;
        const float depth = depthOf({ hub.x, 0.0f, hub.z }, normal);
        constexpr float NEARLY = 0.05f; // Metres it reaches down
        if (!isUpright || depth < -NEARLY) continue;
        m_isDown = true;

        constexpr float STIFFNESS = 110.0f, DAMPING = 7.0f, DEEPEST = 0.16f; // For each wheel
        const float into = glm::dot(m_velocity, normal);
        const float sag  = settings.gravity / (2.0f * STIFFNESS);
        const float load = std::max(STIFFNESS * (std::clamp(depth, 0.0f, DEEPEST) + (depth > 0.0f ? sag : 0.0f)) - DAMPING * into, 0.0f);
        m_velocity += normal * load * dt;
        if (depth <= DEEPEST) continue;
        m_centre += glm::dvec3(normal * (depth - DEEPEST));
        if (into < 0.0f) m_velocity -= normal * into * 0.6f; // One wheel after the other
        if (into < -4.0f) m_shaken = 0.4f;
    }

    // 2. Everything else is hard, and bounces off
    static const glm::vec3 POINTS[] = { { 0.0f, 0.42f, -1.65f }, { 0.0f, 0.45f, 0.2f }, { 0.0f, 0.95f, 2.75f }, { 0.0f, 2.1f, 0.0f }, { 0.0f, 2.45f, -0.9f },
                                        { -2.4f, 0.76f, -0.4f }, { 2.4f, 0.76f, -0.4f }, { -2.8f, 2.42f, -0.9f }, { 2.8f, 2.42f, -0.9f } };
    float     deepest = 0.0f;
    glm::vec3 out = UP;
    for (const glm::vec3& point : POINTS)
    {
        glm::vec3   normal;
        const float depth = depthOf(point, normal);
        if (depth > deepest) { deepest = depth; out = normal; }
    }
    if (deepest > 0.0f)
    {
        m_centre += glm::dvec3(out * deepest);
        const float into = glm::dot(m_velocity, out);
        constexpr float BOUNCE = 0.4f, RUBBING = 0.75f, HARD = 3.0f; // Share, share of the speed that is left, metres per second
        if (into < 0.0f) m_velocity -= out * into * (1.0f + (into < -HARD ? BOUNCE : 0.0f));
        if (into < -HARD)
        {
            m_velocity *= RUBBING;
            m_shaken    = 0.8f;
        }
        // Its nose comes up, and it turns the right way up
        m_pitching += (std::clamp(2.0f * (0.25f - m_pitch), -2.0f, 2.0f) - m_pitching) * share(12.0f, dt);
        m_isDown    = true;
    }
    if (!m_isDown) return;
    m_sinceGround = 0.0f;
    if (m_isAfloat) return;

    // 3. Wheels roll ahead and not sideways. S brakes, and then pushes it back a little, or it could get stuck
    const glm::vec3 normal = world.normal(static_cast<float>(m_centre.x), static_cast<float>(m_centre.z));
    glm::vec3 ahead = nose();
    ahead = glm::normalize(ahead - normal * glm::dot(ahead, normal));
    const glm::vec3 side = glm::cross(ahead, normal);
    constexpr float GRIP = 6.0f; // Metres per second, per second. Enough to stand across a slope
    const float slides = glm::dot(m_velocity, side);
    m_velocity -= side * (std::abs(slides) < GRIP * dt ? slides : slides * share(9.0f, dt) + std::copysign(0.5f * GRIP * dt, slides));
    const float rolls = glm::dot(m_velocity, ahead);
    constexpr float BACKWARDS = 1.6f, ROLLING = 0.5f, HELD = 1.5f; // Metres per second, its square, metres per second
    const bool  isBraked = wish.stop || wish.way.y < 0.0f;
    const bool  backsUp  = !wish.stop && wish.way.y < 0.0f && m_throttle <= 0.0f && rolls < 0.3f;
    if (backsUp)       m_velocity -= ahead * (rolls + BACKWARDS) * share(3.0f, dt);
    else if (isBraked) m_velocity -= ahead * std::clamp(rolls, -settings.brakes * dt, settings.brakes * dt);
    else
    {
        // Stands without rolling away, as long as the propeller does not pull
        const float slows = m_throttle < 0.05f && std::abs(rolls) < HELD ? settings.brakes : ROLLING;
        m_velocity -= ahead * std::clamp(rolls, -slows * dt, slows * dt);
    }
}

void Biplane::touchWater(const Wish& wish, const World& world, float dt)
{
    constexpr float WATERLINE = 0.3f, HIGHEST_WAVE = 6.0f, REACH = 0.75f; // Metres below its centre, above the sea, below the waterline
    m_isAfloat = false;
    if (!world.sea || m_centre.y > world.seaLevel + HIGHEST_WAVE) return;
    const float x = static_cast<float>(m_centre.x), z = static_cast<float>(m_centre.z);
    const Sea   sea  = world.sea(x, z);
    const float deep = sea.height - (static_cast<float>(m_centre.y) - WATERLINE); // Of its waterline
    if (deep < -REACH || sea.height < world.height(x, z)) return;

    const float wet = std::clamp((deep + REACH) / REACH, 0.0f, 1.0f);
    const float into = -m_velocity.y;
    constexpr float SPLASHING = 1.5f; // Metres per second
    if (m_sinceGround > 0.4f && into > SPLASHING)
    {
        for (const float side : { -1.0f, 1.0f })
        {
            const glm::vec3 at = onBody({ 0.8f * side, 0.0f, -0.7f });
            m_stirs.push_back({ { at.x, sea.height, at.z }, 0.9f, std::min(2.0f + into, 7.0f), true });
        }
    }

    // Floats on its waterline
    constexpr float AFLOAT = 0.25f, FIRMNESS = 26.0f, CALM = 5.0f;
    m_velocity.y += (std::max(settings.gravity + FIRMNESS * deep, 0.0f) - CALM * wet * (m_velocity.y - sea.velocity.y)) * dt;
    const float slowed = std::exp(-1.5f * wet * dt);
    m_velocity.x *= slowed;
    m_velocity.z *= slowed;
    if (deep > -AFLOAT)
    {
        m_isAfloat    = true;
        m_sinceGround = 0.0f;
        const glm::vec2 way  = heading();
        const float     pace = glm::dot(Heading::flat(m_velocity), way);
        const float     goal = wish.stop ? 0.0f : wish.way.y > 0.0f ? settings.paddling : wish.way.y < 0.0f ? -1.5f : 0.0f;
        const float     push = wish.way.y != 0.0f && !wish.stop ? (goal - pace) * 7.0f : 0.0f;
        m_velocity.x += way.x * push * dt;
        m_velocity.z += way.y * push * dt;
    }

    const float speed = glm::length(Heading::flat(m_velocity));
    constexpr float SPACING = 0.8f; // Metres
    m_stirred += speed * dt;
    if (m_stirred < SPACING || speed < 0.6f) return;
    m_stirred = 0.0f;
    const glm::vec3 at = onBody({ 0.0f, 0.4f, -1.0f });
    m_stirs.push_back({ { at.x, sea.height, at.z }, 0.6f, std::min(0.4f + 0.3f * speed, 4.0f), speed > 5.0f });
}

void Biplane::keepOut(const World& world, const glm::dvec3& before, float dt)
{
    // Its body, and both wings
    const glm::vec2 moved = Heading::flat(m_centre - before);
    const glm::vec2 way = heading(), right(-way.y, way.x);
    const float     wide = std::abs(std::cos(m_roll));
    const glm::vec2 circles[] = { way * 0.8f, -way * 1.5f, right * 1.9f * wide + way * 0.5f, -right * 1.9f * wide + way * 0.5f };
    for (const glm::vec2& circle : circles)
    {
        const glm::vec2 goal = Heading::flat(m_centre) + circle;
        glm::vec3       ignored(m_velocity);
        const glm::vec2 shift = world.slide(goal - moved, goal, dt, ignored) - goal;
        const float     distance = glm::length(shift);
        if (distance < 0.003f) continue;
        m_centre.x += shift.x;
        m_centre.z += shift.y;

        const glm::vec2 out  = shift / distance;
        const float     into = glm::dot(Heading::flat(m_velocity), out);
        if (into >= 0.0f) continue;
        constexpr float BOUNCE = 0.35f, HARD = 4.0f, SWINGING = 0.12f;
        const float blow = -(1.0f + BOUNCE) * into;
        m_velocity.x += out.x * blow;
        m_velocity.z += out.y * blow;
        m_yawing     += std::clamp((circle.y * out.x - circle.x * out.y) * blow * SWINGING, -2.0f, 2.0f);
        if (into < -HARD) m_shaken = 0.8f;
    }
}

void Biplane::sound(const Wish& wish, float dt)
{
    const float rush  = std::min(glm::length(m_velocity) / settings.topSpeed, 1.5f);
    const bool  isOn  = !wish.stop || m_throttle > 0.02f;
    const float pitch = 0.6f + 0.65f * m_throttle + 0.25f * rush;
    m_voice.pitch  += (pitch - m_voice.pitch) * share(5.0f, dt);
    m_voice.volume += ((isOn ? 0.45f + 0.5f * m_throttle : 0.25f) - m_voice.volume) * share(5.0f, dt);
}

Vehicle::PlacedPart Biplane::part(std::string_view name) const
{
    const Joint origin = body();
    const auto  place  = [&](const glm::vec3& pivot, const glm::quat& rotation) -> PlacedPart
    {
        return { pivot, { origin.position + origin.rotation * pivot, origin.rotation * rotation } };
    };
    constexpr float FLAPS = 0.33f, RUDDER = 0.42f, STICK = 0.15f; // Radians

    if (name == "Propeller") return place(m_frame.propeller, glm::angleAxis(m_turned, BACK));
    if (name == "Rudder")    return place(m_frame.rudder, glm::angleAxis(m_rudder * RUDDER, UP));
    if (name == "Elevator")  return place(m_frame.elevator, glm::angleAxis(-m_elevator * FLAPS, RIGHT));
    if (name == "TailWheel") return place(m_frame.tailWheel, glm::angleAxis(m_rudder * RUDDER, UP));
    if (name == "WheelL")    return place(m_frame.wheels[0], glm::angleAxis(-m_rolled, RIGHT));
    if (name == "WheelR")    return place(m_frame.wheels[1], glm::angleAxis(-m_rolled, RIGHT));
    if (name == "Stick")     return place(m_frame.stick, glm::angleAxis(m_elevator * STICK, RIGHT) * glm::angleAxis(-m_ailerons * STICK, BACK));
    if (name.starts_with("Aileron"))
    {
        // The one on the side that goes down points up
        const bool isRight = name.ends_with("R"), isLow = name.starts_with("AileronLow");
        return place(m_frame.ailerons[(isLow ? 2 : 0) + (isRight ? 1 : 0)], glm::angleAxis((isRight ? -1.0f : 1.0f) * m_ailerons * FLAPS, RIGHT));
    }
    return { glm::vec3(0.0f), origin };
}
