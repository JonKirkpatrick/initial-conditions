#include "environment/Quadruped.h"
#include "environment/Heading.h"
#include "environment/Limbs.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Limbs;

namespace {

// Share of the stride at which each foot comes down: left hind, right hind, left front, right front
constexpr std::array<float, 4> WALK{ 0.0f, 0.5f, 0.25f, 0.75f }, GALLOP{ 0.0f, 0.12f, 0.45f, 0.58f };
constexpr float WALK_STANCE = 0.62f, GALLOP_STANCE = 0.27f; // Shares of the stride

float part(float x) { return x - std::floor(x); }

} // namespace

Quadruped::Frame Quadruped::Frame::of(const Model& model)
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

Quadruped::Quadruped(const Frame& frame, const Settings& settings, const Habits& habits, glm::vec2 place, glm::vec2 heading,
                     std::uint32_t seed, const World& world)
    : Animal(habits, frame.joints[Head], place, heading, seed, world), settings(settings), m_frame(frame)
{
    m_ground = m_position.y;
    for (int i = 0; i < LEGS; ++i)
    {
        const glm::vec3 at = m_position + turned(m_yaw) * rest(i);
        m_legs[i].place = { at.x, world.height(at.x, at.z), at.z };
    }
    for (int i = 0; i < 30; ++i) pose(world, 1.0f / 30.0f); // Settles on uneven ground
}

float Quadruped::landsAt(int leg) const { return glm::mix(WALK[leg], GALLOP[leg], m_haste); }
float Quadruped::stance() const { return glm::mix(WALK_STANCE, GALLOP_STANCE, m_haste); }
float Quadruped::period() const
{
    constexpr float REACH = 1.25f; // Lengths of its legs that it goes on over a foot
    return std::min(glm::mix(settings.walkTime, settings.runTime, m_haste), REACH * m_frame.joints[ThighL].y / (stance() * std::max(m_speed, 0.01f)));
}

glm::vec3 Quadruped::rest(int leg) const
{
    const glm::vec3& at = leg < 2 ? m_frame.toe : m_frame.paw;
    return { leg % 2 == 0 ? -at.x : at.x, 0.0f, at.z };
}

// -------------------------------------------------------------------------
// How it gets there
// -------------------------------------------------------------------------

void Quadruped::go(const World& world, float dt)
{
    const bool  flees = m_doing == Doing::Fleeing, going = flees || m_doing == Doing::Going;
    const float off   = going ? wrapped(m_wantedYaw - m_yaw) : 0.0f;

    // Slower round bends, and almost on the spot to turn about
    const float wanted = !going ? 0.0f : (flees ? settings.runSpeed : settings.walkSpeed) * std::clamp(1.35f - std::abs(off), 0.12f, 1.0f);
    m_speed = stepTowards(m_speed, wanted, (wanted > m_speed ? settings.gains : 1.4f * settings.gains) * dt);
    const float hurry = glm::smoothstep(1.4f * settings.walkSpeed, std::max(0.75f * settings.runSpeed, 1.6f * settings.walkSpeed), m_speed);
    m_haste = stepTowards(m_haste, hurry, 5.0f * dt);

    const float turn = settings.turnSpeed * (1.0f + m_haste);
    m_yaw = wrapped(m_yaw + std::clamp(off, -turn * dt, turn * dt));
    if (m_speed <= 0.0f) return;

    const glm::vec2 here = Heading::flat(m_position), wish = here + heading() * (m_speed * dt);
    glm::vec2 there = world.slide ? world.slide(here, wish, dt) : wish;
    const float lowest = world.waterAt(there) + 0.1f, floor = world.height(there.x, there.y);
    if (floor < lowest && floor < m_position.y) there = here; // It will not get its feet wet
    const float went = glm::distance(here, there);
    if (went < 0.25f * m_speed * dt)
    {
        m_speed = std::min(m_speed, 0.3f * settings.walkSpeed); // Something is in the way
        if (!flees) m_tries += 5.0f * dt;
    }
    m_position.x = there.x;
    m_position.z = there.y;
}

void Quadruped::step(const World& world, float dt)
{
    constexpr float TOO_FAR = 0.06f, STEP = 0.28f; // Metres off, and seconds for a step while it stands
    const float furthest = glm::mix(0.50f, 0.72f, m_haste); // Lengths of its legs that a foot may stay behind, or to the side in a bend
    const bool strides = m_speed > 0.05f;
    if (strides) m_phase = part(m_phase + dt / period());

    const glm::quat upright = turned(m_yaw);
    const glm::vec2 ahead = heading();
    const float     reach = 0.5f * stance() * period() * m_speed; // Metres in front of where it stands at rest
    const float     legs  = m_frame.joints[ThighL].y;

    int swinging = 0;
    for (const Leg& leg : m_legs) swinging += !leg.isDown;
    for (int i = 0; i < LEGS; ++i)
    {
        Leg&        leg   = m_legs[i];
        const glm::vec2 home = Heading::flat(m_position + upright * rest(i));
        const float since = part(m_phase - landsAt(i));
        const bool  comes = since < leg.since - 0.5f; // Down, right now
        leg.since = since;
        if (leg.isDown)
        {
            const bool lifts = strides ? since >= stance() || glm::distance(home, Heading::flat(leg.place)) > furthest * legs : swinging < 2 && glm::distance(home, Heading::flat(leg.place)) > TOO_FAR
                                                                  && m_legs[i ^ 1].isDown && m_legs[i ^ 2].isDown;
            if (!lifts) continue;
            leg.isDown = false;
            leg.from   = leg.place;
            leg.swung  = 0.0f;
            ++swinging;
        }

        // To where it will be needed by the time it comes down
        const float left = strides ? std::max((1.0f - since) * period(), 0.0f) : STEP * (1.0f - leg.swung);
        const bool  lands = strides ? comes || leg.swung > 0.999f : left <= dt;
        leg.swung = lands ? 1.0f : std::min(leg.swung + (1.0f - leg.swung) * dt / std::max(left, dt), 1.0f);
        const glm::vec2 to = home + ahead * (strides ? m_speed * left + reach : 0.0f);
        const glm::vec2 at = lands ? Heading::flat(leg.place) : glm::mix(Heading::flat(leg.from), to, glm::smoothstep(0.0f, 1.0f, leg.swung));
        const float     floor = world.height(at.x, at.y);
        if (lands)
        {
            leg.place.y = floor;
            leg.isDown  = true;
            continue;
        }
        const float line = glm::mix(leg.from.y, world.height(to.x, to.y), leg.swung);
        const float lift = legs * glm::mix(strides ? 0.12f : 0.07f, 0.24f, m_haste);
        leg.place = { at.x, std::max(line, floor) + lift * std::sin(glm::pi<float>() * leg.swung), at.y };
    }
}

void Quadruped::advance(const World& world, float dt)
{
    m_arrives = 0.8f + 0.3f * m_speed;
    think(world, dt);
    go(world, dt);
    step(world, dt);
    m_position.y = world.height(m_position.x, m_position.z);
    m_age += dt;
}

void Quadruped::update(const World& world, float dt)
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

void Quadruped::pose(const World& world, float dt)
{
    const auto& joints = m_frame.joints;
    const bool  stands = m_speed < 0.05f;
    m_grazes += ((m_doing == Doing::Grazing && stands ? 1.0f : 0.0f) - m_grazes) * share(1.8f, dt);
    m_alert  += ((m_doing == Doing::Watching ? 1.0f : 0.0f) - m_alert) * share(4.0f, dt);

    // The ground below the hind feet and the front ones
    const glm::vec2 here = Heading::flat(m_position), ahead = heading();
    const float before = -m_frame.paw.z, behind = m_frame.toe.z;
    const glm::vec2 fore = here + ahead * before, hind = here - ahead * behind;
    const float low = world.height(hind.x, hind.y), high = world.height(fore.x, fore.y);
    const float rise = (high - low) / (before + behind);
    m_ground += (low + rise * behind - m_ground) * share(14.0f, dt);
    m_tilt   += (std::clamp(std::atan(rise), -0.7f, 0.7f) - m_tilt) * share(9.0f, dt);

    // Its head turns to whom it watches, and sometimes just around
    float look = 0.0f;
    if (m_doing == Doing::Watching && world.threat)
        look = std::clamp(wrapped(yawOf(Heading::flat(*world.threat) - here) - m_yaw), -1.3f, 1.3f);
    else if (m_doing == Doing::Resting) look = 0.7f * std::sin(m_age * 0.5f) * glm::smoothstep(0.1f, 0.8f, std::sin(m_age * 0.19f));
    m_look = stepTowards(m_look, look, 2.2f * dt);
    for (float& twitch : m_twitch)
    {
        twitch = std::max(twitch - 4.0f * dt, 0.0f);
        if (random(0.0f, 1.0f) < 0.3f * dt) twitch = 1.0f;
    }

    // Radians and metres. Walking it nods twice in a stride; galloping it rocks once
    const float walks = std::min(m_speed / settings.walkSpeed, 1.0f) * (1.0f - m_haste), runs = m_haste * settings.bounds;
    const float legs  = joints[ThighL].y;
    const float bob   = legs * (0.012f * walks * wave(2.0f * m_phase, 0.15f) + 0.075f * runs * (wave(m_phase, 0.90f) - 0.4f))
                      + 0.003f * std::sin(m_age * 2.2f);
    const float pitch = 0.09f * runs * wave(m_phase, 0.30f), curl = 0.13f * runs * wave(m_phase, 0.95f);
    const float front = m_tilt + pitch - 0.5f * curl, rear = m_tilt + pitch + 0.5f * curl;
    const float sway  = 0.035f * walks * wave(m_phase, 0.0f);

    const glm::quat upright = turned(m_yaw), toLocal = glm::inverse(upright);
    const glm::vec3 origin(m_position.x, m_ground, m_position.z);
    const glm::vec3 middle = 0.5f * (joints[Rump] + joints[Chest]);
    const auto on = [&](float angle, const glm::vec3& point)
    {
        return middle + UP * (bob - m_drop) + noseUp(angle) * (point - middle);
    };
    std::array<Joint, PART_COUNT> local; // Facing north, with the ground below it at 0

    // Feet first, as the body goes down if a leg is too short
    struct Limb { glm::vec3 hip, heel; glm::quat sole; float upper, lower; };
    std::array<Limb, LEGS> limbs;
    float missing = 0.0f;
    for (int i = 0; i < LEGS; ++i)
    {
        Leg&       leg   = m_legs[i];
        const bool back  = i < 2;
        const int  side  = i % 2;
        const int  first = (back ? ThighL : ArmL) + side, second = (back ? ShinL : ForeL) + side, last = (back ? FootL : HandL) + side;
        const glm::vec3 foot = toLocal * (leg.place - origin);
        const float     off  = foot.z - rest(i).z; // Metres it is behind
        const float     lean = std::atan2(off, legs);

        // The end of the leg leans with it, rolls off over the toes, and folds while it swings
        const float fold = leg.isDown ? 0.0f : (back ? 0.65f : 1.15f) * (0.45f + 0.55f * m_haste) * (stands ? 0.4f : 1.0f)
                                             * std::sin(glm::pi<float>() * std::pow(leg.swung, 0.8f));
        float slope = -(back ? 0.9f : 0.75f) * lean - fold;
        if (settings.flatFeet) slope = std::min(slope + 0.12f, 0.0f);
        leg.slope += (slope - leg.slope) * share(30.0f, dt);

        Limb& limb = limbs[i];
        limb.sole  = noseUp(leg.slope + (settings.flatFeet ? m_tilt : 0.0f));
        const glm::vec3& tip = back ? m_frame.toe : m_frame.paw;
        limb.heel  = foot - limb.sole * (glm::vec3(rest(i).x, tip.y, tip.z) - joints[last]);
        limb.hip   = on(back ? rear : front, joints[first]);
        if (!back) limb.hip.z += std::clamp(0.22f * off, -0.12f * legs, 0.12f * legs); // The shoulder blade slides along
        limb.upper = glm::length(flat(joints[second] - joints[first]));
        limb.lower = glm::length(flat(joints[last] - joints[second]));
        const float longest = 0.99f * (limb.upper + limb.lower);
        const float along = glm::length(glm::vec2(limb.hip.x - limb.heel.x, limb.hip.z - limb.heel.z));
        const float most  = std::sqrt(std::max(longest * longest - along * along, 0.0f));
        const float bears = leg.isDown ? 1.0f : glm::smoothstep(0.6f, 1.0f, leg.swung); // It only has to reach when it comes down
        missing = std::max(missing, bears * (limb.hip.y + m_drop - limb.heel.y - most));
    }
    const float was = m_drop;
    const float fastest = 2.2f * legs * dt; // Or it would jolt
    m_drop = std::clamp(std::max(std::min(missing, m_drop + fastest), m_drop * (1.0f - share(5.0f, dt))), 0.0f, 0.4f * legs);

    local[Chest] = { on(front, joints[Chest]), noseUp(front) };
    local[Rump]  = { on(rear, joints[Rump]), turned(sway) * noseUp(rear) };
    local[Tail]  = { on(rear, joints[Tail]), noseUp(0.4f * rear - 0.5f * m_haste) * turned(0.16f * std::sin(m_age * 1.9f)) };

    // The neck does most of the grazing, and shares the looking around with the head
    const float chews = 0.05f * m_grazes * std::sin(m_age * 1.3f);
    const float neck  = 0.4f * front + settings.neckUp * m_alert - (settings.neckDown - 0.8f * m_tilt) * m_grazes
                      - 0.12f * m_haste + 0.05f * walks * wave(2.0f * m_phase, 0.4f) - 0.12f * runs * wave(m_phase, 0.30f) + chews;
    const float face  = 0.3f * neck * (1.0f - m_grazes) - (settings.headDown - m_tilt) * m_grazes;
    local[Neck] = { on(front, joints[Neck]), turned(0.45f * m_look) * noseUp(neck) };
    local[Head] = { local[Neck].position + local[Neck].rotation * (joints[Head] - joints[Neck]), turned(m_look) * noseUp(face) };
    for (int side = 0; side < 2; ++side)
    {
        const float flick = 0.45f * std::sin(m_twitch[side] * glm::pi<float>());
        local[EarL + side] = { local[Head].position + local[Head].rotation * (joints[EarL + side] - joints[Head]),
                               local[Head].rotation * noseUp(0.5f * m_haste) * turned(side == 0 ? flick : -flick) };
    }

    for (int i = 0; i < LEGS; ++i)
    {
        const bool  back = i < 2;
        const int   side = i % 2;
        const int   first = (back ? ThighL : ArmL) + side, second = (back ? ShinL : ForeL) + side, last = (back ? FootL : HandL) + side;
        const Limb& limb = limbs[i];
        const glm::vec3 hip = limb.hip - UP * (m_drop - was);
        const auto [knee, end] = bent(limb.upper, limb.lower, hip, limb.heel, back); // Knees point ahead, and elbows behind
        local[first]  = { hip, aimed(flat(joints[second] - joints[first]), knee - hip) };
        local[second] = { knee, aimed(flat(joints[last] - joints[second]), end - knee) };
        local[last]   = { end, limb.sole };
    }
    for (int part = 0; part < PART_COUNT; ++part)
        m_joints[part] = { origin + upright * local[part].position, upright * local[part].rotation };
}
