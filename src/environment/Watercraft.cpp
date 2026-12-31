#include "environment/Watercraft.h"
#include "environment/Heading.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

const glm::vec3 UP(0.0f, 1.0f, 0.0f), RIGHT(1.0f, 0.0f, 0.0f), BACK(0.0f, 0.0f, 1.0f);

constexpr float KEEL      = 0.38f; // Metres below its waterline
constexpr float TOP       = 1.25f; // Metres above it
constexpr float DRAUGHT   = 0.28f; // Metres it has to come up until nothing carries it
constexpr float HALF_LONG = 0.95f, HALF_WIDE = 0.55f; // Where it feels the waves

float share(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }

} // namespace

Watercraft::Frame Watercraft::Frame::of(const Model& model)
{
    Frame frame{};
    for (const ModelNode& node : model.nodes())
    {
        if (node.name == "Propeller") frame.propeller = node.origin;
        if (node.name == "Rudder")    frame.rudder    = node.origin;
        if (node.name == "PlaneL")    frame.planes[0] = node.origin;
        if (node.name == "PlaneR")    frame.planes[1] = node.origin;
        if (node.name == "Yoke")      frame.yoke      = node.origin;
        if (node.name == "column")    frame.column    = node.origin;
        if (node.name == "Canopy")    frame.canopy    = node.origin;
        if (node.name == "seat")      frame.seat      = node.origin;
    }
    return frame;
}

Watercraft::Watercraft(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world)
    : Vehicle({ .radius = 0.75f, .height = TOP, .reach = { 0.9f, 1.5f }, .seat = frame.seat,
                .eyes = { 0.0f, 0.78f, 0.08f }, .lamp = { 0.0f, 0.38f, -1.1f }, .turnsToLook = false,
                .shovesOrbs = true, .floats = true,
                .grip = { frame.seat + glm::vec3(0.115f, 0.36f, -0.56f), { 0.0f, 0.2f, -0.8f }, "Yoke" } }),
      m_frame(frame), m_position(place), m_yaw(std::atan2(-heading.x, -heading.y))
{
    m_position.y = std::max(world.sea(place.x, place.z).height, world.height(place.x, place.z) + KEEL);
}

glm::vec2 Watercraft::heading() const { return { -std::sin(m_yaw), -std::cos(m_yaw) }; }

Vehicle::Joint Watercraft::body() const
{
    return { position(), glm::angleAxis(m_yaw, UP) * glm::angleAxis(m_pitch, RIGHT) * glm::angleAxis(-m_roll, BACK) };
}

void Watercraft::bump(const glm::vec3& shift, const glm::vec3& change)
{
    m_position += glm::dvec3(shift);
    m_velocity += change;
}

bool Watercraft::canLeave() const
{
    constexpr float AFLOAT = 0.35f, SLOW = 0.6f; // Metres, metres per second
    return !isInAir() && m_depth < AFLOAT && glm::length(Heading::flat(m_velocity)) < SLOW;
}

void Watercraft::update(const Wish& wish, const World& world, float dt)
{
    constexpr float LONGEST_FRAME = 0.1f, FINE_STEP = 1.0f / 120.0f;
    dt = std::min(dt, LONGEST_FRAME);
    m_stirs.clear();
    m_time = std::fmod(m_time + dt, 1000.0f);

    const int   count = std::max(static_cast<int>(std::ceil(dt / FINE_STEP - 0.01f)), 1);
    const float part  = dt / static_cast<float>(count);
    const glm::dvec3 before = m_position;
    for (int i = 0; i < count; ++i) step(wish, world, part);
    if (world.slide) keepOut(world, before, dt);

    constexpr float OPENING_TIME = 0.4f; // Seconds
    m_open     = std::clamp(m_open + (wish.open ? dt : -dt) / OPENING_TIME, 0.0f, 1.0f);
    m_steering += (wish.stop ? 0.0f - m_steering : wish.way.x - m_steering) * share(7.0f, dt);

    const float push = wish.stop ? 0.0f : wish.way.y;
    m_spinning += (push * 26.0f - m_spinning) * share(4.0f, dt);
    m_turned    = std::remainder(m_turned + m_spinning * dt, glm::two_pi<float>());

    stirWater(world, dt);
    sound(wish, dt);
}

void Watercraft::step(const Wish& wish, const World& world, float dt)
{
    const glm::vec2 ahead = heading(), right(-ahead.y, ahead.x);

    // What carries it at its bow, stern and sides: the sea, or land that is higher
    const auto carriedAt = [&](glm::vec2 offset, bool& onLand)
    {
        const float x = static_cast<float>(m_position.x) + offset.x, z = static_cast<float>(m_position.z) + offset.y;
        const float water = world.sea(x, z).height, land = world.height(x, z) + KEEL;
        onLand = land > water;
        return std::max(water, land);
    };
    bool land[4];
    const float bow  = carriedAt(ahead * HALF_LONG, land[0]),  stern     = carriedAt(-ahead * HALF_LONG, land[1]);
    const float left = carriedAt(-right * HALF_WIDE, land[2]), starboard = carriedAt(right * HALF_WIDE, land[3]);
    const float x = static_cast<float>(m_position.x), z = static_cast<float>(m_position.z);
    const Sea   sea    = world.sea(x, z);
    const float ground = world.height(x, z);

    m_depth = (bow + stern + left + starboard) * 0.25f - static_cast<float>(m_position.y);
    const int   onLand = std::count(std::begin(land), std::end(land), true);
    const float wet    = std::clamp(1.0f + m_depth / DRAUGHT, 0.0f, 1.0f);
    m_isAground = onLand > 0 && wet > 0.0f;
    m_isUnder   = m_depth > TOP;
    if (wet > 0.0f) m_inAir = 0.0f;
    else
    {
        m_inAir  += dt;
        m_falling = std::max(-m_velocity.y, 0.0f);
    }

    // Air lasts for a while. Once it is gone, some has to be taken in before the next dive
    constexpr float ENOUGH = 0.5f; // Share of it
    m_air = std::clamp(m_air + (m_isUnder ? -1.0f : settings.refill) * dt, 0.0f, settings.air);
    if (m_air <= 0.0f) m_isSpent = true;
    else if (m_air > settings.air * ENOUGH) m_isSpent = false;

    // Up and down. Waves are felt less and less with depth
    const float calm    = std::exp(-1.1f * std::max(m_depth, 0.0f));
    const float room    = sea.height - ground - KEEL - 0.1f;
    const float deepest = std::min(settings.deepest, room);
    const bool  isAsked = wish.dive && !wish.stop && !m_isSpent && deepest > 0.5f;
    if (!wish.stop && wish.jump && m_depth > 0.7f) m_isBlown = true;
    if (m_depth <= 0.0f || wish.stop) m_isBlown = false;

    const float current = sea.velocity.y * calm;
    float lift;
    if (m_isBlown)
        lift = m_velocity.y < settings.leap ? 15.0f : 0.0f;
    else if (isAsked && wet > 0.0f)
    {
        constexpr float SINKS = 2.4f, RISES = 2.0f, FIRMNESS = 4.5f;
        lift = (std::clamp((m_depth - deepest) * 2.2f, -SINKS, RISES) - m_velocity.y) * FIRMNESS;
    }
    else
    {
        constexpr float SPARE = 1.75f, WATER_DRAG = 5.0f; // Times its weight, per second
        const float carried = std::clamp(1.0f + m_depth / DRAUGHT, 0.0f, SPARE);
        lift = settings.gravity * (carried - 1.0f) - WATER_DRAG * wet * (m_velocity.y - current);
    }
    m_velocity.y += lift * dt;

    // Ahead and sideways, compared to the water
    glm::vec2 drift = Heading::flat(sea.velocity) * (0.6f * calm * wet);
    if (m_isAground || wish.stop) drift = glm::vec2(0.0f);
    glm::vec2 speed = Heading::flat(m_velocity) - drift;
    float pace  = glm::dot(speed, ahead);
    float aside = glm::dot(speed, right);
    const float under = glm::smoothstep(0.3f, 1.2f, m_depth);
    const float top   = glm::mix(settings.topSpeed, settings.topUnder, under);
    if (wet > 0.0f)
    {
        const float gas = wish.stop ? 0.0f : wish.way.y;
        // The propeller has nothing to push against on land
        const float grip = wet * (1.0f - 0.25f * static_cast<float>(onLand));
        if (gas > 0.0f)      pace += settings.push * gas * grip * std::max(1.0f - pace / top, pace > top ? -0.3f : 0.0f) * dt * 1.4f;
        else if (gas < 0.0f) pace += settings.push * gas * grip * (pace > 0.0f ? 1.2f : std::max(1.0f + pace / settings.backwards, 0.0f)) * dt;
        pace  *= std::exp(-(wish.stop ? 2.2f : gas == 0.0f ? 0.45f : 0.04f) * wet * dt);
        aside *= std::exp(-2.6f * wet * dt);
    }
    speed = ahead * pace + right * aside + drift;

    if (m_isAground)
    {
        // Slides back into the water it came from
        constexpr float RUBBING = 1.6f; // Per second, with all of it on land
        const glm::vec3 normal = world.normal(x, z);
        const float     share  = static_cast<float>(onLand) * 0.25f;
        speed *= std::exp(-RUBBING * share * dt);
        speed += glm::vec2(normal.x, normal.z) * (settings.gravity * 0.8f * share * dt);
        const float up = -glm::dot(speed, glm::vec2(normal.x, normal.z));
        if (up > 0.0f) speed *= std::exp(-4.0f * share * dt);
    }

    // Without a driver it stays where it was left
    constexpr float SLOW = 0.5f; // Metres per second
    const glm::dvec2 place(m_position.x, m_position.z);
    if (!wish.stop) m_isMoored = false;
    else if (!m_isMoored && canLeave() && glm::length(speed) < SLOW)
    {
        m_isMoored = true;
        m_mooring  = place;
    }
    if (m_isMoored)
    {
        if (m_isAground) m_mooring = place;
        speed += glm::vec2(m_mooring - place) * (1.5f * dt);
    }
    m_velocity.x = speed.x;
    m_velocity.z = speed.y;

    // The rudder needs water that streams past it, which the propeller also provides
    const float stream = std::clamp(std::abs(pace) / 5.0f + (wish.stop ? 0.0f : 0.35f * std::abs(wish.way.y)), 0.0f, 1.0f);
    const float astern = pace < -0.3f ? -1.0f : 1.0f;
    const float turn   = -m_steering * settings.turning * stream * astern;
    m_yawing += (turn - m_yawing) * share(3.2f * wet, dt);
    m_yaw     = std::remainder(m_yaw + m_yawing * dt, glm::two_pi<float>());

    // Lies on the waves, leans into bends, lifts its nose with speed, and below points where it goes
    const float quick = std::clamp(pace / settings.topSpeed, 0.0f, 1.0f);
    float pitch, roll, firmness;
    if (wet > 0.0f)
    {
        const float push = wish.stop ? 0.0f : std::max(wish.way.y, 0.0f);
        const float climbs = std::atan2(m_velocity.y, std::max(std::abs(pace), 3.5f));
        pitch    = glm::mix(std::atan((bow - stern) / (2.0f * HALF_LONG)) * calm + 0.07f * push + 0.05f * quick, 0.8f * climbs, under);
        roll     = std::atan((left - starboard) / (2.0f * HALF_WIDE)) * 0.8f * calm + 0.38f * m_steering * std::clamp(pace / 9.0f, -0.3f, 1.0f);
        firmness = 38.0f;
    }
    else
    {
        // Follows its own way through the air
        pitch    = 0.85f * std::atan2(m_velocity.y, std::max(std::abs(pace), 3.0f));
        roll     = 0.0f;
        firmness = 14.0f;
    }
    pitch = std::clamp(pitch, -0.95f, 0.95f);
    const float slowing = 1.3f * std::sqrt(firmness);
    m_pitching += ((pitch - m_pitch) * firmness - m_pitching * slowing) * dt;
    m_rolling  += ((roll - m_roll) * firmness - m_rolling * slowing) * dt;
    m_pitch    += m_pitching * dt;
    m_roll     += m_rolling * dt;

    const float planes = isAsked ? std::clamp((deepest - m_depth) * 0.5f, 0.0f, 0.45f) : m_depth > 0.5f ? -0.35f : 0.0f;
    m_planing += (planes - m_planing) * share(6.0f, dt);

    m_position += glm::dvec3(m_velocity) * static_cast<double>(dt);

    // Never into the bed
    const float lowest = world.height(static_cast<float>(m_position.x), static_cast<float>(m_position.z)) + KEEL;
    if (m_position.y < lowest)
    {
        m_position.y = lowest;
        m_velocity.y = std::max(m_velocity.y, 0.0f);
    }
}

void Watercraft::keepOut(const World& world, const glm::dvec3& before, float dt)
{
    // Two circles, one behind the other. What stops only one of them turns it
    constexpr float AWAY = 0.65f; // Metres from its middle
    const glm::vec2 ahead = heading();
    glm::vec2 moved[2];
    for (int i = 0; i < 2; ++i)
    {
        const glm::vec2 end   = ahead * (i == 0 ? AWAY : -AWAY);
        const glm::vec2 start = Heading::flat(before) + end, goal = Heading::flat(m_position) + end;
        glm::vec3 ignored(m_velocity);
        moved[i] = world.slide(start, goal, dt, ignored) - goal;
        const float distance = glm::length(moved[i]);
        if (distance < 0.003f) { moved[i] = glm::vec2(0.0f); continue; }

        constexpr float BOUNCE = 0.3f;
        const glm::vec2 out  = moved[i] / distance;
        const float     into = glm::dot(Heading::flat(m_velocity), out);
        if (into >= 0.0f) continue;
        m_velocity.x -= out.x * into * (1.0f + BOUNCE);
        m_velocity.z -= out.y * into * (1.0f + BOUNCE);
    }
    const glm::vec2 shift = (moved[0] + moved[1]) * 0.5f, twist = (moved[0] - moved[1]) * 0.5f;
    m_position.x += shift.x;
    m_position.z += shift.y;
    m_yaw        += std::clamp((ahead.y * twist.x - ahead.x * twist.y) / AWAY, -0.1f, 0.1f);
}

void Watercraft::stirWater(const World& world, float dt)
{
    const glm::vec2 ahead = heading(), right(-ahead.y, ahead.x), at = Heading::flat(m_position);
    const float     pace  = glm::length(Heading::flat(m_velocity));
    const auto      onSea = [&](glm::vec2 place) { return glm::vec3(place.x, world.sea(place.x, place.y).height, place.y); };

    constexpr float HARD = 1.2f; // Metres per second
    if (m_inAir <= 0.0f && m_falling > 0.0f)
    {
        if (m_falling > HARD && !m_isAground)
        {
            m_stirs.push_back({ onSea(at + ahead * 0.7f), 0.6f, m_falling, true });
            m_stirs.push_back({ onSea(at - ahead * 0.6f), 0.5f, m_falling * 0.8f, true });
        }
        m_falling = 0.0f;
    }

    // A wake from its stern, and spray from either side of its bow
    constexpr float SLOWEST = 0.7f, SPACING = 0.55f; // Metres per second, metres
    if (m_inAir > 0.0f || m_isAground || m_depth > 0.9f || pace < SLOWEST) return;
    m_stirred += pace * dt;
    if (m_stirred < SPACING) return;
    m_stirred   = 0.0f;
    m_stirsLeft = !m_stirsLeft;
    const float side = m_stirsLeft ? -1.0f : 1.0f;
    m_stirs.push_back({ onSea(at - ahead * 1.2f + right * (0.25f * side)), 0.45f, pace, false });
    constexpr float SPRAYS = 5.0f;
    if (pace > SPRAYS) m_stirs.push_back({ onSea(at + ahead * 0.9f + right * (0.6f * side)), 0.22f, std::min(pace * 0.32f, 4.0f), true });
}

void Watercraft::sound(const Wish& wish, float dt)
{
    const bool  isPushed = !wish.stop && wish.way.y != 0.0f;
    const float quick    = std::min(glm::length(Heading::flat(m_velocity)) / settings.topSpeed, 1.0f);
    float pitch  = 0.55f + 0.55f * quick + (isPushed ? 0.12f : 0.0f) + (isInAir() && isPushed ? 0.35f : 0.0f);
    float volume = isPushed ? 0.75f : 0.4f;
    if (m_isUnder)
    {
        volume *= 0.55f;
        pitch  *= 0.8f;
        constexpr float WARNING = 5.0f; // Seconds of air that are left when it starts to stutter
        if (m_air < WARNING) pitch *= 1.0f + 0.12f * std::copysign(1.0f, std::sin(m_time * 22.0f));
    }
    m_voice.pitch  += (pitch - m_voice.pitch) * share(9.0f, dt);
    m_voice.volume += (volume - m_voice.volume) * share(6.0f, dt);
}

Vehicle::PlacedPart Watercraft::part(std::string_view name) const
{
    const Joint origin = body();
    const auto  turned = [&](const glm::vec3& pivot, const glm::quat& turn) -> PlacedPart
    {
        return { pivot, { onBody(pivot), origin.rotation * turn } };
    };

    if (name == "Propeller") return turned(m_frame.propeller, glm::angleAxis(m_turned, BACK));
    if (name == "Rudder")    return turned(m_frame.rudder, glm::angleAxis(0.55f * m_steering, UP));
    if (name == "PlaneL")    return turned(m_frame.planes[0], glm::angleAxis(-m_planing, RIGHT));
    if (name == "PlaneR")    return turned(m_frame.planes[1], glm::angleAxis(-m_planing, RIGHT));
    if (name == "Yoke")      return turned(m_frame.yoke, glm::angleAxis(-0.9f * m_steering, glm::normalize(m_frame.column - m_frame.yoke)));
    if (name == "Canopy" || name == "Glass")
    {
        constexpr float WIDE = 1.66f; // Radians, over to its right side
        return turned(m_frame.canopy, glm::angleAxis(-WIDE * glm::smoothstep(0.0f, 1.0f, m_open), BACK));
    }
    return { glm::vec3(0.0f), origin };
}
