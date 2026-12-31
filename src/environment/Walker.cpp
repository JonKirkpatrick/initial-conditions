#include "environment/Walker.h"
#include "environment/Heading.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

constexpr float     MOVING  = 0.25f; // Metres per second. Below that it stands
constexpr float     LONGEST = 0.985f; // Share of its full length that a leg stretches to
const     glm::vec3 UP(0.0f, 1.0f, 0.0f), RIGHT(1.0f, 0.0f, 0.0f), BACK(0.0f, 0.0f, 1.0f);

glm::quat turned(float yaw) { return glm::angleAxis(yaw, UP); }

float wrapped(float angle) { return std::remainder(angle, glm::two_pi<float>()); }

/// Share of the way to a goal that is covered in a time.
float share(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }

/// Angle from straight down towards the back, seen from the side.
float backwards(const glm::vec3& v) { return std::atan2(v.z, -v.y); }

/// Metres that the ground rises per metre in either direction.
glm::vec2 riseOf(const glm::vec3& normal) { return glm::vec2(-normal.x, -normal.z) / std::max(normal.y, 0.3f); }

/// Turn that takes one upright direction to another, by the shortest way.
glm::quat tilting(const glm::vec3& up)
{
    return glm::normalize(glm::quat(1.0f + glm::dot(UP, up), glm::cross(UP, up)));
}

} // namespace

Walker::Frame Walker::Frame::of(const Model& model)
{
    Frame frame;
    for (const ModelNode& node : model.nodes())
    {
        for (int part = 0; part < PART_COUNT; ++part)
            if (node.name == PART_NAMES[part]) frame.joints[part] = node.origin;
        if (node.name == "seat") frame.seat = node.origin;
    }
    return frame;
}

Walker::Walker(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world)
    : Vehicle({ .radius = RADIUS, .height = HEIGHT, .reach = { 0.9f, 0.9f }, .seat = frame.seat, .eyes = { 0.0f, 1.64f, 0.22f },
                .lamp = { 0.0f, 1.12f, -1.0f }, .turnsToLook = true, .shovesOrbs = false,
                .grip = { frame.seat + glm::vec3(0.33f, 0.44f, -0.36f), { 0.1f, -0.35f, -0.9f }, "" } }),
      m_frame(frame), m_position(place), m_yaw(std::atan2(-heading.x, -heading.y))
{
    m_position.y = world.height(place.x, place.z);
    for (int side = 0; side < 2; ++side) putDown(m_legs[side], side, world, 0.0f);
    m_steps.clear();
    for (int i = 0; i < 60; ++i) carryBody(world, 1.0f / 60.0f); // Settles on uneven ground
    bend();
}

Vehicle::PlacedPart Walker::part(std::string_view name) const
{
    const auto it   = std::ranges::find(PART_NAMES, name);
    const int  part = it != PART_NAMES.end() ? static_cast<int>(it - PART_NAMES.begin()) : Body;
    return { m_frame.joints[part], m_joints[part] };
}

void Walker::bump(const glm::vec3& shift, const glm::vec3& change)
{
    m_position += glm::vec3(shift.x, 0.0f, shift.z);
    m_velocity += glm::vec3(change.x, 0.0f, change.z);
    m_isResting = false;
}

glm::vec2 Walker::heading() const { return { -std::sin(m_yaw), -std::cos(m_yaw) }; }

glm::vec2 Walker::restingPlace(int side) const
{
    const glm::vec3 offset = turned(m_yaw) * m_frame.joints[FootL + side];
    return { m_position.x + offset.x, m_position.z + offset.z };
}

void Walker::lift(Leg& leg) const
{
    leg.swings  = true;
    leg.swung   = 0.0f;
    leg.from    = leg.foot;
    leg.fromYaw = leg.yaw;
}

void Walker::putDown(Leg& leg, int side, const World& world, float force)
{
    if (!leg.swings)
    {
        const glm::vec2 place = restingPlace(side);
        leg.foot = { place.x, 0.0f, place.y };
    }
    leg.foot.y = world.height(leg.foot.x, leg.foot.z);
    leg.up     = world.normal(leg.foot.x, leg.foot.z);
    leg.yaw    = m_yaw;
    leg.pitch  = 0.0f;
    leg.swings = false;
    m_steps.push_back({ leg.foot, side == 0, force });
}

void Walker::update(const Wish& wish, const World& world, float dt)
{
    m_steps.clear();
    constexpr float LONGEST_STEP = 1.0f / 60.0f, LONGEST_FRAME = 0.1f;
    dt = std::min(dt, LONGEST_FRAME);
    const int count = std::max(static_cast<int>(std::ceil(dt / LONGEST_STEP - 0.01f)), 1);
    for (int i = 0; i < count; ++i) advance(wish, world, dt / static_cast<float>(count));
}

void Walker::advance(const Wish& wish, const World& world, float dt)
{
    moveOver(wish, world, dt);
    moveFeet(world, dt);
    carryBody(world, dt);
    m_aim += (wish.aim - m_aim) * share(12.0f, dt);
    bend();

    const auto stands = [](const Leg& leg) { return !leg.swings; };
    m_isResting = !m_isInAir && !m_strides && glm::length(m_velocity) < 0.01f && std::abs(m_squat) < 0.002f
        && std::all_of(m_legs.begin(), m_legs.end(), stands) && std::abs(m_aim - wish.aim) < 0.01f && m_effort < 0.01f;
}

void Walker::moveOver(const Wish& wish, const World& world, float dt)
{
    const float left = wrapped(std::atan2(-wish.facing.x, -wish.facing.y) - m_yaw);
    const float turn = std::clamp(left * share(14.0f, dt), -settings.turnSpeed * dt, settings.turnSpeed * dt);
    m_yaw = wrapped(m_yaw + turn);

    const glm::vec2 ahead = heading(), right(-ahead.y, ahead.x);
    glm::vec2 pace(m_velocity.x, m_velocity.z);
    const glm::vec2 before = pace;

    // Slower to the sides and backwards, and in the water
    const glm::vec2 way(wish.way.x * settings.sideways, wish.way.y * (wish.way.y < 0.0f ? settings.sideways : 1.0f));
    const float depth = std::max(world.seaLevel - m_position.y, 0.0f);
    const float steep = glm::length(way) > 0.0f
        ? std::abs(glm::dot(riseOf(world.normal(m_position.x, m_position.z)), glm::normalize(right * way.x + ahead * way.y))) : 0.0f;
    const float speed = (wish.run ? settings.runSpeed : settings.walkSpeed) / (1.0f + 0.4f * steep)
                      * glm::mix(1.0f, 0.45f, glm::clamp(depth / settings.deepest, 0.0f, 1.0f));
    const glm::vec2 change = (right * way.x + ahead * way.y) * speed - pace;
    const float     most   = settings.grip * (m_isInAir ? 0.25f : 1.0f) * dt;
    pace += glm::length(change) > most ? glm::normalize(change) * most : change;

    if (!m_isInAir)
    {
        // Neither up a slope that is too steep nor on into deep water
        const glm::vec3 normal = world.normal(m_position.x, m_position.z);
        const glm::vec2 downhill(normal.x, normal.z);
        const float     steepness = glm::length(downhill);
        if (steepness > 0.01f)
        {
            const glm::vec2 down    = downhill / steepness;
            constexpr float TOO_STEEP = 0.72f; // Sine, about 46 degrees
            if (steepness > TOO_STEEP)    pace += down * std::max(-glm::dot(pace, down), 0.0f);
            if (depth > settings.deepest) pace -= down * std::max(glm::dot(pace, down), 0.0f);
        }
    }

    if (wish.jump && !m_jumpWasHeld && !m_isInAir)
    {
        m_isInAir    = true;
        m_velocity.y = settings.jumpKick;
        for (Leg& leg : m_legs) lift(leg);
    }
    m_jumpWasHeld = wish.jump;

    const glm::vec2 from(m_position.x, m_position.z);
    glm::vec3 velocity(pace.x, m_velocity.y, pace.y);
    const glm::vec2 to = world.slide ? world.slide(from, from + pace * dt, dt, velocity) : from + pace * dt;
    m_position.x = to.x;
    m_position.z = to.y;
    m_velocity   = velocity;

    const glm::vec2 gained = (glm::vec2(velocity.x, velocity.z) - before) / dt;
    m_gained += (glm::vec2(glm::dot(gained, right), glm::dot(gained, ahead)) - m_gained) * share(8.0f, dt);
}

void Walker::swing(Leg& leg, int side, const World& world, float left, float ahead, float lift, float dt)
{
    leg.swung += (1.0f - leg.swung) * std::min(dt / std::max(left, dt), 1.0f);

    // It comes down as far ahead of its hip as it will be behind it when it is lifted again
    const glm::vec2 pace(m_velocity.x, m_velocity.z);
    const glm::vec2 goal  = restingPlace(side) + pace * (std::max(left - dt, 0.0f) + ahead);
    const float     u     = leg.swung;
    const float     along = glm::smoothstep(0.0f, 1.0f, u);
    const glm::vec2 place = glm::mix(glm::vec2(leg.from.x, leg.from.z), goal, along);

    const float arc     = std::sin(glm::pi<float>() * u);
    const float started = std::max(leg.from.y - world.height(leg.from.x, leg.from.z), 0.0f); // In the air, after a jump
    leg.foot  = { place.x, world.height(place.x, place.y) + arc * lift + started * (1.0f - along), place.y };
    leg.up    = glm::normalize(glm::mix(leg.up, world.normal(place.x, place.y), share(15.0f, dt)));
    leg.yaw   = leg.fromYaw + wrapped(m_yaw - leg.fromYaw) * along;
    leg.pitch = m_effort * (0.25f + 0.35f * m_haste) * (u < 0.6f ? -std::sin(glm::pi<float>() * u / 0.6f)
                                                                 : 0.5f * std::sin(glm::pi<float>() * (u - 0.6f) / 0.4f));
}

void Walker::moveFeet(const World& world, float dt)
{
    const glm::vec2 pace(m_velocity.x, m_velocity.z);
    const float     speed = glm::length(pace);

    if (m_isInAir)
    {
        // They dangle a little behind
        m_strides = false;
        for (int side = 0; side < 2; ++side)
        {
            Leg& leg = m_legs[side];
            const glm::vec2 rest = restingPlace(side) - pace * 0.02f;
            const float     tuck = m_velocity.y > 0.0f ? 0.12f : 0.0f;
            const glm::vec3 goal(rest.x, m_position.y + tuck, rest.y);
            leg.foot  += glm::vec3(pace.x, m_velocity.y, pace.y) * dt;
            leg.foot  += (goal - leg.foot) * share(14.0f, dt);
            leg.foot.y = std::max(leg.foot.y, world.height(leg.foot.x, leg.foot.z));
            leg.up     = glm::normalize(glm::mix(leg.up, UP, share(8.0f, dt)));
            leg.yaw   += wrapped(m_yaw - leg.yaw) * share(14.0f, dt);
            leg.pitch += (-0.35f - leg.pitch) * share(8.0f, dt);
        }
        return;
    }

    // Longer strides the faster it goes, and less time on the ground. Sideways the legs do not reach as far
    const glm::vec2 ahead = heading();
    const float sidewards = speed > MOVING ? std::abs(pace.x * ahead.y - pace.y * ahead.x) / speed : 0.0f;
    const float steep     = speed > MOVING ? std::abs(glm::dot(riseOf(world.normal(m_position.x, m_position.z)), pace)) / speed : 0.0f;
    const float haste     = glm::clamp((speed - settings.walkSpeed) / (settings.runSpeed - settings.walkSpeed), 0.0f, 1.0f);
    m_haste += (haste - m_haste) * share(8.0f, dt);
    m_duty   = glm::mix(0.62f, 0.36f, m_haste);
    const float length = glm::mix(glm::mix(0.7f, 1.5f, std::min(speed / settings.walkSpeed, 1.0f)), 3.0f, m_haste)
                       * glm::mix(1.0f, 0.6f, sidewards) / (1.0f + 0.9f * steep);
    const float height = glm::mix(0.17f, 0.3f, m_haste);

    if (speed > MOVING)
    {
        const float rate = speed / length; // Strides per second
        if (!m_strides)
        {
            // Off with the foot that is furthest behind
            m_strides = true;
            const auto behind = [&](int side)
            {
                const glm::vec2 offset = restingPlace(side) - glm::vec2(m_legs[side].foot.x, m_legs[side].foot.z);
                return m_legs[side].swings ? 1.0e3f : glm::dot(offset, pace);
            };
            m_phase = behind(0) > behind(1) ? m_duty + 0.5f : m_duty;
        }
        else m_phase += rate * dt;
        m_phase -= std::floor(m_phase);

        for (int side = 0; side < 2; ++side)
        {
            Leg&        leg   = m_legs[side];
            const float phase = std::fmod(m_phase + (side == 0 ? 0.5f : 0.0f), 1.0f);
            if (phase < m_duty)
            {
                if (leg.swings) putDown(leg, side, world, glm::mix(0.5f, 1.0f, m_haste));
                continue;
            }
            if (!leg.swings) lift(leg);
            swing(leg, side, world, (1.0f - phase) / rate, 0.5f * m_duty / rate, height, dt);
        }
        return;
    }

    // Standing, or turning on the spot: one foot after the other goes to where it belongs
    m_strides = false;
    constexpr float STEP_TIME = 0.24f, AWAY = 0.1f, TWISTED = 0.35f; // Seconds, metres, radians
    for (int side = 0; side < 2; ++side)
    {
        Leg& leg = m_legs[side];
        if (leg.swings)
        {
            swing(leg, side, world, (1.0f - leg.swung) * STEP_TIME, 0.0f, 0.1f, dt);
            if (leg.swung > 0.999f) putDown(leg, side, world, 0.35f);
            continue;
        }
        const float away = glm::distance(restingPlace(side), glm::vec2(leg.foot.x, leg.foot.z));
        if (!m_legs[1 - side].swings && (away > AWAY || std::abs(wrapped(m_yaw - leg.yaw)) > TWISTED)) lift(leg);
    }
}

void Walker::carryBody(const World& world, float dt)
{
    const float ground = world.height(m_position.x, m_position.z);
    const glm::vec3 normal = world.normal(m_position.x, m_position.z);
    const glm::vec2 rise   = riseOf(normal);

    if (m_isInAir)
    {
        m_velocity.y -= settings.gravity * dt;
        m_position.y += m_velocity.y * dt;
        if (m_position.y <= ground && m_velocity.y <= 0.0f)
        {
            // Knees bend to take the blow
            m_squatPace  = std::max(m_velocity.y * 0.55f, -4.0f);
            const float force = glm::clamp(-m_velocity.y / 6.0f, 0.4f, 1.0f);
            m_position.y = ground;
            m_velocity.y = 0.0f;
            m_isInAir    = false;
            for (int side = 0; side < 2; ++side) putDown(m_legs[side], side, world, force);
        }
    }
    else
    {
        // As high as the ground below its feet, but no higher than its legs reach
        const float hip = m_frame.joints[ThighL].y, ankle = m_frame.joints[FootL].y;
        const float reach = LONGEST * (glm::distance(m_frame.joints[ThighL], m_frame.joints[ShinL])
                                       + glm::distance(m_frame.joints[ShinL], m_frame.joints[FootL]));
        float goal = ground;
        for (const Leg& leg : m_legs) goal += leg.swings ? ground : leg.foot.y;
        goal /= 3.0f;

        // Knees bend more on a slope, to reach the feet further down
        constexpr float CROUCH = 0.2f, MOST = 0.14f; // Metres per metre of rise, metres
        goal -= std::min(CROUCH * glm::length(rise), MOST);
        for (int side = 0; side < 2; ++side)
        {
            const Leg& leg = m_legs[side];
            if (leg.swings) continue;
            const glm::vec3 hipOffset = turned(m_yaw) * m_frame.joints[ThighL + side];
            const float     away      = glm::distance(glm::vec2(m_position.x + hipOffset.x, m_position.z + hipOffset.z),
                                                      glm::vec2(leg.foot.x, leg.foot.z));
            goal = std::min(goal, leg.foot.y + ankle + std::sqrt(std::max(reach * reach - away * away, 0.04f)) - hip);
        }

        // An edge is steeper than any slope it could walk down, so there it is left to fall
        const float along    = glm::length(glm::vec2(m_velocity.x, m_velocity.z));
        const float climbing = std::clamp(glm::dot(rise, glm::vec2(m_velocity.x, m_velocity.z)), -along, along);
        m_position.y += climbing * dt;
        m_position.y += (goal - m_position.y) * share(14.0f, dt);

        constexpr float DROP = 0.5f; // Metres. The ground is gone
        if (m_position.y - ground > DROP)
        {
            m_isInAir    = true;
            constexpr float FASTEST = 2.0f; // Metres per second
            m_velocity.y = std::clamp(climbing, -FASTEST, 0.0f);
            for (Leg& leg : m_legs) lift(leg);
        }
    }

    constexpr float STIFFNESS = 190.0f, DAMPING = 17.0f;
    m_squatPace += (-STIFFNESS * m_squat - DAMPING * m_squatPace) * dt;
    m_squat      = std::clamp(m_squat + m_squatPace * dt, -0.32f, 0.08f);

    // Highest over the standing leg in a walk, and between two steps in a run
    m_effort += ((m_strides ? 1.0f : 0.0f) - m_effort) * share(8.0f, dt);
    const float beat = std::cos(2.0f * glm::two_pi<float>() * (m_phase - 0.5f * m_duty));
    m_sway = m_squat + m_effort * beat * glm::mix(0.02f, -0.055f, m_haste);

    // Leans into its speed, and a bit with the slope
    const glm::vec2 ahead = heading(), right(-ahead.y, ahead.x);
    const float lean = 0.3f * std::atan(glm::dot(rise, ahead)) - 0.05f * m_haste * m_effort - 0.012f * m_gained.y;
    const float side = std::cos(glm::two_pi<float>() * (m_phase - 0.5f * m_duty)); // 1 = on the right leg
    const float tilt = 0.3f * std::atan(glm::dot(rise, right)) - 0.012f * m_gained.x - 0.03f * side * m_effort;
    m_lean += (std::clamp(lean, -0.35f, 0.35f) - m_lean) * share(12.0f, dt);
    m_tilt += (std::clamp(tilt, -0.35f, 0.35f) - m_tilt) * share(12.0f, dt);
}

void Walker::bend()
{
    // The body leans about the height of its hips
    const glm::quat facing = turned(m_yaw);
    const glm::quat body   = facing * glm::angleAxis(m_lean, RIGHT) * glm::angleAxis(m_tilt, BACK);
    const glm::vec3 pivot(0.0f, m_frame.joints[ThighL].y, 0.0f);
    m_joints[Body] = { m_position + UP * m_sway + pivot - body * pivot, body };

    for (int side = 0; side < 2; ++side)
    {
        const Leg&      leg  = m_legs[side];
        const glm::vec3 knee = m_frame.joints[ShinL + side] - m_frame.joints[ThighL + side];
        const glm::vec3 shin = m_frame.joints[FootL + side] - m_frame.joints[ShinL + side];
        const float     a = glm::length(knee), b = glm::length(shin);

        const glm::quat foot  = tilting(leg.up) * turned(leg.yaw) * glm::angleAxis(leg.pitch, RIGHT);
        const glm::vec3 ankle = leg.foot + foot * glm::vec3(0.0f, m_frame.joints[FootL + side].y, 0.0f);
        const glm::vec3 hip   = onBody(m_frame.joints[ThighL + side]);

        // Leans the whole leg sideways first. After that it is a triangle seen from the side
        glm::vec3   way  = glm::inverse(body) * (ankle - hip);
        const float roll = std::atan2(way.x, -way.y);
        way = { 0.0f, -std::hypot(way.x, way.y), way.z };
        const float length = std::clamp(glm::length(way), std::abs(a - b) + 0.15f, LONGEST * (a + b));
        way = glm::normalize(way) * length;

        const float     bent  = std::acos(std::clamp((a * a + length * length - b * b) / (2.0f * a * length), -1.0f, 1.0f));
        const float     thigh = backwards(way) + bent; // Its knees point backwards
        const glm::vec3 lower = way - a * glm::vec3(0.0f, -std::cos(thigh), std::sin(thigh));

        const glm::quat aside     = body * glm::angleAxis(roll, BACK);
        const glm::quat thighTurn = aside * glm::angleAxis(backwards(knee) - thigh, RIGHT);
        const glm::quat shinTurn  = aside * glm::angleAxis(backwards(shin) - backwards(lower), RIGHT);

        m_joints[ThighL + side] = { hip, thighTurn };
        m_joints[ShinL + side]  = { hip + thighTurn * knee, shinTurn };
        m_joints[FootL + side]  = { m_joints[ShinL + side].position + shinTurn * shin, foot };
        m_joints[GunL + side]   = { onBody(m_frame.joints[GunL + side]), body * glm::angleAxis(m_aim, RIGHT) };
    }
}
