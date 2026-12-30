#include "environment/Hare.h"
#include "environment/Heading.h"
#include "environment/Limbs.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Limbs;

namespace {

// Of a whole hop
constexpr float FRONT_LANDS = 0.58f, FRONT_APART = 0.07f; // The right front paw first, then the left one
constexpr float HIND_STANCE = 0.465f, FRONT_STANCE = 0.248f; // Metres the legs can reach comfortably
constexpr float HIND_MIDDLE = 0.0125f, FRONT_MIDDLE = 0.211f; // Metres in front of its middle

} // namespace

Hare::Frame Hare::Frame::of(const Model& model)
{
    Frame frame;
    for (const ModelNode& node : model.nodes())
    {
        for (int part = 0; part < PART_COUNT; ++part)
            if (node.name == PART_NAMES[part]) frame.joints[part] = node.origin;
        if (node.name == "eye") frame.eye = node.origin;
        if (node.name == "toe") frame.toe = node.origin;
        if (node.name == "paw") frame.paw = node.origin;
    }
    return frame;
}

Hare::Hare(const Frame& frame, const Habits& habits, glm::vec2 place, glm::vec2 heading, std::uint32_t seed, const World& world)
    : Animal(habits, frame.joints[Head], place, heading, seed, world), m_frame(frame)
{
    m_stride    = settings.stride;
    m_time      = settings.hopTime;
    m_ground    = m_position.y;
    for (int i = 0; i < PAWS; ++i)
    {
        const glm::vec2 at = restingPlace(i);
        m_paws[i].place = { at.x, world.height(at.x, at.y), at.y };
    }
    for (int i = 0; i < 30; ++i) pose(world, 1.0f / 30.0f); // Settles on uneven ground
}

// -------------------------------------------------------------------------
// How it gets there
// -------------------------------------------------------------------------

float Hare::stanceOf(bool hind) const
{
    return hind ? std::min(HIND_STANCE, 0.42f * m_stride) : std::min(FRONT_STANCE, 0.24f * m_stride);
}

float Hare::landsAt(int paw) const { return paw < 2 ? 0.0f : FRONT_LANDS + (paw == 2 ? FRONT_APART : 0.0f); }

float Hare::landsAhead(bool hind) const { return (hind ? HIND_MIDDLE : FRONT_MIDDLE) + 0.5f * stanceOf(hind); }

float Hare::beginsAt() const { return std::max((landsAhead(true) + m_frame.toe.z) / m_stride, 0.02f); }

glm::vec2 Hare::restingPlace(int paw) const
{
    const glm::vec3& rest  = paw < 2 ? m_frame.toe : m_frame.paw;
    const glm::vec2  ahead = heading(), right(-ahead.y, ahead.x);
    return Heading::flat(m_position) + right * (paw % 2 == 0 ? -rest.x : rest.x) - ahead * rest.z;
}

void Hare::hop(const World& world, float dt)
{
    const bool flees = m_doing == Doing::Fleeing;
    const bool going = flees || m_doing == Doing::Going;
    constexpr float SHORTEST = 0.7f; // Metres
    m_stops = !going;

    // Longer or shorter hops from one to the next. While the feet are down they have to keep to what they began
    const float stride = flees ? settings.fleeStride : going ? settings.stride : SHORTEST;
    const float time   = flees ? settings.fleeTime : settings.hopTime;
    m_stride += (stride - m_stride) * share(flees ? 9.0f : 5.0f, dt);
    m_time   += (time - m_time) * share(6.0f, dt);

    const float turn = flees ? 6.0f : 3.2f; // Radians per second
    if (going) m_yaw = wrapped(m_yaw + std::clamp(wrapped(m_wantedYaw - m_yaw), -turn * dt, turn * dt));

    const float speed = m_stride / m_time;
    const glm::vec2 here = Heading::flat(m_position), ahead = heading(), right(-ahead.y, ahead.x);
    glm::vec2 there = world.slide ? world.slide(here, here + ahead * (speed * dt), dt) : here + ahead * (speed * dt);
    const float lowest = world.waterAt(there) + 0.1f, floor = world.height(there.x, there.y);
    if (floor < lowest && floor < m_position.y) there = here; // It will not get its feet wet
    const float went = glm::distance(here, there);
    m_position.x = there.x;
    m_position.z = there.y;
    if (went < 0.25f * speed * dt && !flees) m_tries += 5.0f * dt; // Something is in the way

    const float before = m_phase;
    m_phase += dt / m_time;
    if (m_phase >= 1.0f) m_phase -= 1.0f;

    for (int i = 0; i < PAWS; ++i)
    {
        Paw&       paw   = m_paws[i];
        const bool hind  = i < 2;
        const float down = stanceOf(hind) / m_stride; // Share of the hop
        float since = m_phase - landsAt(i);
        if (since < 0.0f) since += 1.0f;
        const float left = 1.0f - since; // Share of the hop until it comes down again

        if (since < down && paw.span > 0.0f && !paw.isDown)
        {
            paw.isDown  = true;
            paw.span    = 0.0f;
            paw.place.y = world.height(paw.place.x, paw.place.z);
        }
        else if (since >= down && paw.isDown)
        {
            paw.isDown = false;
            paw.from   = paw.place;
            paw.span   = left;
        }

        // Roll off over the toes, and swing the foot forward again
        if (hind)
        {
            constexpr float OFF = 1.08f, UPWARDS = 0.28f; // Radians
            const float steep = OFF * std::min(m_stride / 1.5f, 1.0f);
            if (paw.isDown) paw.slope = -steep * glm::smoothstep(0.35f, 1.0f, since / down);
            else
            {
                const float t = std::clamp(1.0f - left / paw.span, 0.0f, 1.0f);
                paw.slope = -steep * (1.0f - glm::smoothstep(0.0f, 0.53f, t))
                          + UPWARDS * std::sin(glm::pi<float>() * glm::smoothstep(0.4f, 1.0f, t));
            }
        }
        if (paw.isDown) continue;

        // To where it will be needed by the time it comes down
        const glm::vec3& rest = hind ? m_frame.toe : m_frame.paw;
        const glm::vec2  to   = there + ahead * (left * m_time * speed + landsAhead(hind)) + right * (i % 2 == 0 ? -rest.x : rest.x);
        const float raw   = std::clamp(1.0f - left / paw.span, 0.0f, 1.0f);
        const float t     = glm::smoothstep(0.0f, 1.0f, raw);
        const glm::vec2 at = glm::mix(Heading::flat(paw.from), to, t);
        const float lift  = (hind ? 0.15f : 0.17f) * std::clamp(m_stride / 1.5f, 0.6f, 1.2f);
        const float floor = std::max(glm::mix(paw.from.y, world.height(to.x, to.y), t), world.height(at.x, at.y));
        paw.place = { at.x, floor + lift * std::sin(glm::pi<float>() * raw), at.y };
    }

    // It sits down where its hind feet are as they are at rest
    const float begins = beginsAt();
    if (m_stops && before < begins && m_phase >= begins)
    {
        m_hops    = false;
        m_settles = 0.45f;
        for (Paw& paw : m_paws)
            if (!paw.isDown) paw.from = paw.place, paw.span = 0.0f, paw.swung = 0.0f;
    }
}

void Hare::sit(const World& world, float dt)
{
    const bool leaves = m_doing == Doing::Fleeing || m_doing == Doing::Going;
    const float off   = leaves ? wrapped(m_wantedYaw - m_yaw) : 0.0f;
    const bool  flees = m_doing == Doing::Fleeing;

    // Turns on the spot first, unless it is in a hurry
    constexpr float AT_MOST = 0.9f; // Radians
    if (leaves && (flees || std::abs(off) < AT_MOST) && m_settles <= 0.0f)
    {
        m_hops   = true;
        m_stride = flees ? 1.3f : 0.8f;
        m_time   = flees ? settings.fleeTime : settings.hopTime;
        m_phase  = beginsAt();
        for (int i = 0; i < PAWS; ++i)
        {
            Paw& paw = m_paws[i];
            if (i < 2)
            {
                paw.place.y = world.height(paw.place.x, paw.place.z);
                paw.isDown  = true;
                continue;
            }
            paw.isDown = false;
            paw.from   = paw.place;
            paw.span   = std::fmod(landsAt(i) - m_phase + 1.0f, 1.0f);
        }
        return;
    }
    if (leaves) m_yaw = wrapped(m_yaw + std::clamp(off, -2.0f * dt, 2.0f * dt));

    if (m_settles > 0.0f)
    {
        // The body comes to rest over the hind feet
        m_settles -= dt;
        const glm::vec2 hind   = 0.5f * (Heading::flat(m_paws[0].place) + Heading::flat(m_paws[1].place));
        const glm::vec2 over   = hind + heading() * m_frame.toe.z;
        const glm::vec2 here   = Heading::flat(m_position), to = glm::mix(here, over, share(9.0f, dt));
        const glm::vec2 there  = world.slide ? world.slide(here, to, dt) : to;
        m_position.x = there.x;
        m_position.z = there.y;
    }

    // Shuffles its feet back below itself, no more than two at a time
    constexpr float TOO_FAR = 0.07f, STEP = 0.12f, LIFT = 0.05f; // Metres, seconds, metres
    int swinging = 0;
    for (const Paw& paw : m_paws) swinging += !paw.isDown;
    for (int i = 0; i < PAWS; ++i)
    {
        Paw& paw = m_paws[i];
        paw.slope += (0.0f - paw.slope) * share(14.0f, dt);
        const glm::vec2 to = restingPlace(i);
        if (paw.isDown)
        {
            if (swinging > 1 || glm::distance(to, Heading::flat(paw.place)) < TOO_FAR) continue;
            paw.isDown = false;
            paw.from   = paw.place;
            paw.swung  = 0.0f;
            ++swinging;
        }
        paw.swung = std::min(paw.swung + dt / STEP, 1.0f);
        const glm::vec2 at = glm::mix(Heading::flat(paw.from), to, paw.swung);
        paw.place = { at.x, glm::mix(paw.from.y, world.height(to.x, to.y), paw.swung) + LIFT * std::sin(glm::pi<float>() * paw.swung), at.y };
        paw.isDown = paw.swung >= 1.0f;
    }
}

void Hare::advance(const World& world, float dt)
{
    m_arrives = 0.7f * m_stride;
    think(world, dt);
    if (m_hops) hop(world, dt);
    else        sit(world, dt);
    m_position.y = world.height(m_position.x, m_position.z);
    m_age += dt;
}

void Hare::update(const World& world, float dt)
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

void Hare::pose(const World& world, float dt)
{
    const auto& rest  = m_frame.joints;
    const float speed = m_stride / 1.55f; // Compared with an ordinary hop
    m_effort += ((m_hops ? 1.0f : 0.0f) - m_effort) * share(m_hops ? 16.0f : 9.0f, dt);
    m_grazes += ((m_doing == Doing::Grazing && !m_hops ? 1.0f : 0.0f) - m_grazes) * share(3.5f, dt);
    m_alert  += ((m_doing == Doing::Watching && !m_hops ? 1.0f : 0.0f) - m_alert) * share(7.0f, dt);

    // The ground below the hind feet and the front ones
    constexpr float BEHIND = 0.2f, BEFORE = 0.25f; // Metres
    const glm::vec2 here = Heading::flat(m_position), ahead = heading();
    const glm::vec2 hind = here - ahead * BEHIND, fore = here + ahead * BEFORE;
    const float low = world.height(hind.x, hind.y), high = world.height(fore.x, fore.y);
    const float rise = (high - low) / (BEHIND + BEFORE);
    m_ground += (low + rise * BEHIND - m_ground) * share(18.0f, dt);
    m_tilt   += (std::clamp(std::atan(rise), -0.8f, 0.8f) - m_tilt) * share(12.0f, dt);

    // Its head turns to whom it watches, and sometimes just around
    float look = 0.0f;
    if (m_doing == Doing::Watching && world.threat)
        look = std::clamp(wrapped(yawOf(Heading::flat(*world.threat) - here) - m_yaw), -1.0f, 1.0f);
    else if (m_doing == Doing::Resting) look = 0.5f * std::sin(m_age * 0.7f) * glm::smoothstep(0.2f, 0.8f, std::sin(m_age * 0.23f));
    m_look = stepTowards(m_look, m_hops ? 0.0f : look, 4.0f * dt);
    for (float& twitch : m_twitch)
    {
        twitch = std::max(twitch - 5.0f * dt, 0.0f);
        if (!m_hops && random(0.0f, 1.0f) < 0.25f * dt) twitch = 1.0f;
    }

    // Radians and metres. Everything here comes from pose() in tools/blender/animals.py
    const float gait = std::min(speed, 1.25f);
    const float fly  = 0.10f * std::max(speed - 1.0f, 0.0f) * std::max(wave(m_phase, 0.40f), 0.0f);
    const auto  mix  = [&](float sitting, float hopping) { return glm::mix(sitting, glm::radians(hopping * gait), m_effort); };
    const float breath = 0.004f * std::sin(m_age * 9.0f);
    const float up    = glm::mix(0.02f + breath + 0.02f * m_alert - 0.03f * m_grazes, 0.055f + 0.085f * gait * wave(m_phase, 0.36f) + fly, m_effort);
    constexpr float CROUCHES = 0.14f; // Metres per radian, as its legs have further to reach on a slope
    const float pitch = mix(glm::radians(15.0f + 7.0f * m_alert - 21.0f * m_grazes), 11.0f * wave(m_phase, 0.24f));
    const float curl  = mix(glm::radians(4.0f), 15.0f * wave(m_phase, 0.98f));
    const float front = m_tilt + pitch - 0.45f * curl, rear = m_tilt + pitch + 0.75f * curl;
    const float nod   = 0.35f * m_tilt + mix(glm::radians(1.5f - 62.0f * m_grazes), 4.0f * wave(m_phase, 0.80f)) - 0.15f * pitch * m_effort;

    const glm::quat upright = turned(m_yaw);
    const glm::vec3 origin(m_position.x, m_ground, m_position.z);
    const glm::vec3 middle(0.0f, 0.41f, 0.05f), body = middle + UP * (up - CROUCHES * std::abs(m_tilt));
    const auto on = [&](float angle, const glm::vec3& point) { return body + noseUp(angle) * (point - middle); };
    std::array<Joint, PART_COUNT> local; // Facing north, with the ground below it at 0

    local[Chest] = { on(front, rest[Chest]), noseUp(front) };
    local[Rump]  = { on(rear, rest[Rump]), noseUp(rear) };
    local[Tail]  = { on(rear, rest[Tail]), noseUp(rear + mix(0.0f, 14.0f * wave(m_phase, 0.55f))) };
    local[Head]  = { on(front, rest[Head]), turned(m_look) * noseUp(nod) };
    for (int side = 0; side < 2; ++side)
    {
        const float back  = mix(glm::radians(4.0f + 14.0f * m_grazes - 6.0f * m_alert), 26.0f + 17.0f * wave(m_phase, 0.62f));
        const float flick = 0.35f * std::sin(m_twitch[side] * glm::pi<float>());
        local[EarL + side] = { local[Head].position + local[Head].rotation * (rest[EarL + side] - rest[Head]),
                               local[Head].rotation * noseUp(back) * glm::angleAxis(side == 0 ? flick : -flick, glm::vec3(0.0f, 0.0f, 1.0f)) };
    }

    const glm::quat toLocal = glm::inverse(upright);
    for (int side = 0; side < 2; ++side)
    {
        const float across = side == 0 ? -1.0f : 1.0f;
        {
            const Paw&      paw  = m_paws[side];
            const glm::vec3 toe  = glm::vec3(across * m_frame.toe.x, m_frame.toe.y, m_frame.toe.z) - rest[FootL + side];
            const glm::quat sole = noseUp(paw.slope + m_tilt);
            const glm::vec3 heel = toLocal * (paw.place - origin) - sole * toe;
            const glm::vec3 hip  = on(rear, rest[ThighL + side]);
            const glm::vec3 upper = flat(rest[ShinL + side] - rest[ThighL + side]), lower = flat(rest[FootL + side] - rest[ShinL + side]);
            // The knee sits a bit further out than the hip and the heel
            const auto [knee, end] = bent(glm::length(upper), glm::length(lower), hip, heel, true);
            local[ThighL + side] = { hip, aimed(upper, knee - hip) };
            local[ShinL + side]  = { knee, aimed(lower, end - knee) };
            local[FootL + side]  = { end, sole };
        }
        {
            const Paw&      paw      = m_paws[2 + side];
            const glm::vec3 shoulder = on(front, rest[ArmL + side]);
            const glm::vec3 upper    = flat(rest[HandL + side] - rest[ArmL + side]), lower = flat(m_frame.paw - rest[HandR]);
            const glm::vec3 to       = toLocal * (paw.place - origin) + UP * (m_frame.paw.y * glm::mix(1.0f, 0.73f, m_effort));
            const auto [elbow, end]  = bent(glm::length(upper), glm::length(lower), shoulder, to, false);
            local[ArmL + side]  = { shoulder, aimed(upper, elbow - shoulder) };
            local[HandL + side] = { elbow, aimed(lower, end - elbow) };
        }
    }

    for (int part = 0; part < PART_COUNT; ++part)
        m_joints[part] = { origin + upright * local[part].position, upright * local[part].rotation };
}
