#include "renderer/FollowCamera.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

constexpr float CLEARANCE = 0.3f;  // Metres it keeps from anything solid
constexpr float NEAREST   = 1.2f;  // Metres from the character
constexpr float LOWEST = -1.3f, HIGHEST = 0.0f; // Radians it may tilt: nearly straight down, and level
const glm::vec3 UP(0.0f, 1.0f, 0.0f);

float ease(float rate, float dt) { return 1.0f - std::exp(-rate * dt); }

/// Glides to a goal without overshooting, and also starts gently: a critically damped spring.
void glide(float& value, float& pace, float goal, float rate, float dt)
{
    const float away  = value - goal;
    const float push  = (pace + rate * away) * dt;
    const float decay = std::exp(-rate * dt);
    pace  = (pace - rate * push) * decay;
    value = goal + (away + push) * decay;
}

/// The larger of two values, but with a bend instead of a corner where they are less than `bend` apart. Never less than either.
float smoothMax(float a, float b, float bend)
{
    const float apart = std::abs(a - b), into = std::max(bend - apart, 0.0f);
    return std::max(a, b) + into * into / (4.0f * bend);
}

} // namespace

glm::quat FollowCamera::aim() const
{
    return glm::angleAxis(m_yaw, UP) * glm::angleAxis(m_pitch, glm::vec3(1.0f, 0.0f, 0.0f));
}

glm::vec2 FollowCamera::ahead() const { return { -std::sin(m_yaw), -std::cos(m_yaw) }; }

void FollowCamera::tilt(float lower)
{
    // No further than it can go, or the way back would seem to do nothing at first
    const float level = styles[style].pitch;
    m_tiltGoal = glm::clamp(m_tiltGoal + lower, LOWEST - level, HIGHEST - level);
}

void FollowCamera::orbit(float clockwise)
{
    if (clockwise == 0.0f) return;
    if (m_recentres) m_round = m_roundPace = 0.0f; // The player knows better
    m_recentres  = false;
    m_sinceRound = 0.0f;
    m_round     -= clockwise;
}

void FollowCamera::recentre(glm::vec2 heading)
{
    m_recentres = true;
    m_sinceRound = 0.0f;
    m_round     = std::remainder(std::atan2(-heading.x, -heading.y) - m_yaw, 2.0f * glm::pi<float>());
    m_tiltGoal  = 0.0f;
}

void FollowCamera::zoom(float clicks)
{
    constexpr float CLOSEST = 2.5f, FURTHEST = 30.0f; // Metres
    const float distance = styles[style].distance;
    scale = glm::clamp(scale * std::pow(0.88f, clicks), CLOSEST / distance, FURTHEST / distance);
}

void FollowCamera::place(const Subject& subject, const glm::quat& orientation)
{
    const glm::vec3 forward = orientation * glm::vec3(0.0f, 0.0f, -1.0f);
    m_yaw        = std::atan2(-forward.x, -forward.z);
    m_tilt       = m_tiltGoal;
    m_pitch      = glm::clamp(styles[style].pitch + m_tilt, LOWEST, HIGHEST);
    m_focus      = glm::vec3(subject.position) + UP * styles[style].headRoom;
    m_reach      = styles[style].distance * scale;
    m_starts     = true;
    m_round      = m_roundPace = 0.0f;
    m_recentres  = false;
    m_drifting   = 0.0f;
    m_turning    = m_tiltPace = m_pitchPace = m_reachPace = 0.0f;
}

void FollowCamera::update(const Subject& subject, const World& world, float dt)
{
    const Style& wanted   = styles[style];
    constexpr float SIGHT = 6.0f, LEVEL = -0.12f; // Metres one can see well below the surface, radians
    constexpr float FOCUSED = 0.4f;               // Share of the distance
    const float  freely   = std::max(wanted.distance * scale * (focuses ? FOCUSED : 1.0f), NEAREST);
    const float  distance = glm::mix(freely, std::min(freely, SIGHT), subject.under);

    // 1. Come round behind the character in its own time, and most calmly while nothing much happens
    constexpr float FULL_PACE = 5.0f, AT_REST = 0.4f; // Metres per second, share of the swing when it stands still
    constexpr float ALMOST_ROUND = 2.8f;              // Radians
    float left = std::remainder(std::atan2(-subject.heading.x, -subject.heading.y) - m_yaw, 2.0f * glm::pi<float>());
    // Facing the camera, either way round is as good. Stick to the one it has taken
    if (std::abs(left) > ALMOST_ROUND && m_turning != 0.0f) left = std::copysign(left, m_turning);
    const float share = std::abs(left) < glm::half_pi<float>() ? std::sin(left) : std::copysign(1.0f, left);
    const float pace  = std::min(std::hypot(subject.velocity.x, subject.velocity.z) / FULL_PACE, 1.0f);
    m_turning += (share * wanted.swing * subject.hurry * glm::mix(AT_REST, 1.0f, pace) - m_turning) * ease(6.0f, dt);
    if (orbits)
    {
        // Follows the hand so closely that it feels direct, but without its jerks
        constexpr float FOLLOWING = 22.0f, COMING_BACK = 6.0f; // Per second
        const float before = m_round;
        glide(m_round, m_roundPace, 0.0f, m_recentres ? COMING_BACK : FOLLOWING, dt);

        // Not at once, not while someone looks closely, and not for a character that stands or comes towards it
        constexpr float PATIENCE = 0.8f, STARTING = 2.5f, LETTING_GO = 12.0f; // Seconds, per second
        m_sinceRound += dt;
        const bool  drifts = m_sinceRound > PATIENCE && !focuses && !m_recentres;
        const float goal   = drifts ? std::sin(left) * drift * pace : 0.0f;
        m_drifting += (goal - m_drifting) * ease(drifts ? STARTING : LETTING_GO, dt);
        m_turning   = (before - m_round) / std::max(dt, 1.0e-4f) + m_drifting;
    }
    else m_round = m_roundPace = m_drifting = 0.0f;
    m_yaw = std::remainder(m_yaw + m_turning * dt, 2.0f * glm::pi<float>());

    // 2. Tilt with the land: down a hill it has to rise above the slope behind it, up a hill it has to see the top
    constexpr float DOWNHILL = 0.85f, UPHILL = 0.45f;    // Share of the slope
    constexpr float SPAN = 4.0f;                         // Metres to either side
    const glm::vec2 here(m_focus.x, m_focus.z), reach = ahead() * SPAN, front = here + reach, rear = here - reach;
    const float slope = std::atan2(world.floor(front.x, front.y) - world.floor(rear.x, rear.y), 2.0f * SPAN);
    constexpr float RESPONSE = 7.0f;                     // Per second, to the player
    const float before = m_tilt;
    glide(m_tilt, m_tiltPace, m_tiltGoal, RESPONSE, dt);
    constexpr float ALONG = 0.8f, UPWARDS = 0.75f; // Share of the climb, radians it may look up at a climbing aeroplane
    const float steepness = glm::mix(slope * (slope < 0.0f ? DOWNHILL : UPHILL), subject.climb * ALONG, subject.flying);
    const float highest   = glm::mix(HIGHEST, UPWARDS, subject.flying);
    float pitch = glm::mix(wanted.pitch, std::max(wanted.pitch, LEVEL), subject.under) + m_tilt + steepness;

    // Rises over any land in between, instead of moving in. Looks a little further, to be in time
    constexpr float MARGIN = 0.6f, FURTHER = 1.4f, STRIDE = 0.5f; // Metres, share of the distance, metres
    for (float along = 1.0f; along < distance * FURTHER; along += STRIDE)
    {
        const glm::vec2 point = here - ahead() * along;
        pitch = std::min(pitch, -std::atan2(world.floor(point.x, point.y) + MARGIN - m_focus.y, along));
    }
    pitch = glm::clamp(pitch, LOWEST, highest);
    // What the player asks for comes through at once, except below what the land allows. The rest takes its time
    const float asked = m_tilt - before;
    if (asked < 0.0f || m_pitch < pitch) m_pitch = asked < 0.0f ? std::max(m_pitch + asked, LOWEST) : std::min(m_pitch + asked, pitch);
    glide(m_pitch, m_pitchPace, pitch, pitch < m_pitch ? 7.0f : 3.0f, dt);

    // 3. Follow it, and the ground below it. Hops should not shake the picture, so its height above the ground
    // counts once it lands or gets far away. The ground always counts, or it would run away from the camera uphill
    constexpr float OFF_THE_GROUND = 1.0f, BELOW = 0.15f; // Metres
    // Looks over its head when squeezed in close, or the character would be all there is to see
    constexpr float SQUEEZED = 0.5f; // Metres
    const float lift = SQUEEZED * (1.0f - glm::smoothstep(1.2f, 2.5f, m_reach));
    const glm::vec3 head = glm::vec3(subject.position) + UP * (wanted.headRoom + lift);
    const float ground   = world.floor(head.x, head.z), above = head.y - ground;
    if (m_starts)
    {
        m_ground = ground;
        m_above  = m_focus.y - ground;
        m_starts = false;
    }
    const float height   = subject.supported || subject.flying > 0.5f ? above : glm::clamp(m_above, above - OFF_THE_GROUND, above + BELOW);
    m_ground  += (ground - m_ground) * ease(12.0f, dt);
    m_above   += (height - m_above) * ease(glm::mix(7.0f, 12.0f, subject.flying), dt); // In the air the land must cancel out
    m_focus.x += (head.x - m_focus.x) * ease(12.0f, dt);
    m_focus.z += (head.z - m_focus.z) * ease(12.0f, dt);
    m_focus.y  = m_ground + m_above;

    // 4. How far back there is room between the props
    const glm::vec3 back = aim() * glm::vec3(0.0f, 0.0f, 1.0f);
    constexpr float STEP = 0.2f;
    float room = distance;
    for (float along = 0.6f; along < distance + STEP; along += STEP)
    {
        const glm::vec3 point = m_focus + back * std::min(along, distance);
        if (!world.isSolid(point, CLEARANCE)) continue;
        room = std::max(along - STEP, NEAREST);
        break;
    }
    glide(m_reach, m_reachPace, room, room < m_reach ? 14.0f : 3.0f, dt);

    // 5. Never below the ground, even while catching up
    m_position   = m_focus + back * m_reach;
    const float floor = world.floor(m_position.x, m_position.z);
    if (subject.under > 0.0f && world.surface)
    {
        constexpr float BELOW_SURFACE = 0.6f; // Metres
        const float highest = world.surface(m_position.x, m_position.z) - BELOW_SURFACE;
        m_position.y = glm::mix(m_position.y, std::min(m_position.y, highest), subject.under);
    }
    constexpr float BEND = 0.4f; // Metres above that where it begins to ease off, or it would stop with a jolt
    m_position.y = smoothMax(m_position.y, floor + CLEARANCE, BEND);

    const glm::vec3 towards = glm::normalize(m_focus - m_position);
    m_orientation = std::abs(towards.y) < 0.999f ? glm::quatLookAt(towards, UP) : aim();

    // 6. Neither the character nor the ground may be cut open
    m_nearest = 0.6f * std::min(m_position.y - floor, glm::distance(m_position, glm::vec3(subject.position)) - 0.6f);
}
