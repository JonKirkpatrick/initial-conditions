#include "environment/Figure.h"
#include "environment/Heading.h"
#include "environment/Limbs.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Limbs;

namespace {

constexpr float TAU = glm::two_pi<float>();
constexpr float STANCE = 0.385f, LONGEST_STANCE = 0.62f; // Metres a foot can carry it along, share of two steps

glm::vec3 mirrored(const glm::vec3& v, float side) { return { v.x * side, v.y, v.z }; }

/// Turn that takes down at rest to a direction, and ahead at rest as near as it can be to another.
glm::quat pointing(const glm::vec3& way, const glm::vec3& front)
{
    const glm::vec3 up = -glm::normalize(way);
    glm::vec3 back = up * glm::dot(front, up) - front;
    if (glm::length(back) < 1.0e-3f) back = glm::cross(std::abs(up.x) < 0.9f ? RIGHT : UP, up);
    back = glm::normalize(back);
    return glm::normalize(glm::quat_cast(glm::mat3(glm::cross(up, back), up, back)));
}

/// Where the joint between two bones goes, and the end of the second one, if the joint sticks out in a direction.
std::array<glm::vec3, 2> reaching(glm::vec2 bones, const glm::vec3& from, const glm::vec3& to, const glm::vec3& outwards)
{
    glm::vec3   along = to - from;
    const float wide  = std::max(glm::length(along), 1.0e-4f);
    along /= wide;
    const float length = std::clamp(wide, std::abs(bones.x - bones.y) + 0.01f, (bones.x + bones.y) * 0.998f);
    const float before = (bones.x * bones.x - bones.y * bones.y + length * length) / (2.0f * length);
    const float aside  = std::sqrt(std::max(bones.x * bones.x - before * before, 0.0f));
    glm::vec3 out = outwards - along * glm::dot(outwards, along);
    out = glm::length(out) > 1.0e-4f ? glm::normalize(out) : AHEAD;
    return { from + along * before + out * aside, from + along * length };
}

} // namespace

Figure::Frame Figure::Frame::of(const Model& model)
{
    Frame frame;
    for (const ModelNode& node : model.nodes())
    {
        for (int part = 0; part < PART_COUNT; ++part)
            if (node.name == PART_NAMES[part]) frame.joints[part] = node.origin;
        if (node.name == "eye") frame.eye = node.origin;
    }
    return frame;
}

Figure::Figure(const Frame& frame, const Settings& settings, const Ball& ball)
    : settings(settings), m_frame(frame)
{
    const auto& at = frame.joints;
    m_arm      = { glm::distance(at[ArmR], at[ForeR]), glm::distance(at[ForeR], at[HandR]) };
    m_leg      = { glm::distance(at[ThighR], at[ShinR]), glm::distance(at[ShinR], at[FootR]) };
    m_standing = at[Body].y;
    m_hipDown  = at[Body].y - at[ThighR].y;
    m_radius   = m_hipDown / 0.8f;
    m_sole     = at[FootR].y + 0.013f; // Its knees are a little bent when it stands
    m_share[ball.seat ? Sitting : Ground] = 1.0f;
    m_facing   = Heading::facing(ball.heading);
    update(ball, [&](float, float) { return ball.centre.y - ball.radius; }, 1.0e-3f);
}

glm::vec3 Figure::onBody(const glm::vec3& point) const
{
    return m_joints[Body].position + m_joints[Body].rotation * (point - m_frame.joints[Body]);
}

void Figure::Pose::add(const Pose& other, float share)
{
    centre += other.centre * share;
    lean   += other.lean * share;
    tilt   += other.tilt * share;
    twist  += other.twist * share;
    knee   += other.knee * share;
    for (int i = 0; i < 2; ++i)
    {
        arms[i].wrist += other.arms[i].wrist * share;
        arms[i].way   += other.arms[i].way * share;
        arms[i].palm  += other.arms[i].palm * share;
        arms[i].elbow += other.arms[i].elbow * share;
        legs[i].ankle += other.legs[i].ankle * share;
        legs[i].toes  += other.legs[i].toes * share;
        legs[i].out   += other.legs[i].out * share;
    }
}

Figure::Arm Figure::arm(const glm::vec3& wrist, const glm::vec3& way, const glm::vec3& palm, const glm::vec3& elbow)
{
    return { wrist, glm::normalize(way), glm::normalize(palm), glm::normalize(elbow) };
}

Figure::Arm Figure::mixed(const Arm& a, const Arm& b, float share)
{
    return { glm::mix(a.wrist, b.wrist, share), glm::mix(a.way, b.way, share), glm::mix(a.palm, b.palm, share), glm::mix(a.elbow, b.elbow, share) };
}

/// Ankle of the right leg: how far apart as a share of that of the hips, and in lengths of the leg, for a body this high above the ground.
glm::vec3 Figure::ankleAt(float apart, float ahead, float up, float body) const
{
    const float length = m_leg.x + m_leg.y;
    return { m_frame.joints[ThighR].x * apart, m_sole + up * length - body, -ahead * length };
}

void Figure::update(const Ball& ball, const Height& height, float dt)
{
    m_time += dt;
    m_steps.clear();
    decide(ball, dt);
    step(ball, dt);

    Pose pose;
    const std::array<Pose, DOING_COUNT> poses{ onGround(ball, height, dt), inAir(ball), rolling(), swimming(ball),
                                               ball.seat ? sitting(ball) : inAir(ball), capped(ball), gliding(ball) };
    float all = 0.0f;
    for (const float share : m_share) all += share;
    for (int i = 0; i < DOING_COUNT; ++i) pose.add(poses[i], m_share[i] / all);
    place(pose, ball);
    m_wasOnGround = ball.onGround;
    if (!ball.onGround) m_fall = -ball.velocity.y;
}

/// What it does, and which way it faces.
void Figure::decide(const Ball& ball, float dt)
{
    // A roll is over once it is upright again
    constexpr float NEARLY = 0.8f, GETTING_UP = 9.0f; // Radians, radians per second
    const bool isRolling = ball.rolls && !ball.seat && !ball.swims;
    const bool isCapped  = ball.onCap && !ball.seat && !ball.swims;
    if (isCapped || m_rolled == 0.0f) m_flips = isCapped;
    const bool turnsOver = !isRolling && !m_flips && m_rolled > 0.0f && m_rolled < TAU - NEARLY;

    const Doing doing = ball.seat ? (ball.seat->in > 0.45f ? Sitting : Air)
                      : isCapped ? Capped : ball.glides && !ball.swims ? Gliding : isRolling || turnsOver ? Rolling : ball.swims ? Swimming : ball.onGround ? Ground : Air;
    constexpr std::array<float, DOING_COUNT> TAKES{ 0.12f, 0.12f, 0.14f, 0.30f, 0.20f, 0.16f, 0.25f }; // Seconds
    for (int i = 0; i < DOING_COUNT; ++i) m_share[i] = stepTowards(m_share[i], i == doing ? 1.0f : 0.0f, dt / TAKES[doing]);

    const float speed = glm::length(Heading::flat(ball.velocity));
    if (isRolling)
    {
        if (ball.onGround) m_rollPace = speed / settings.rollRadius;
        m_rolled = std::fmod(m_rolled + m_rollPace * dt, TAU);
    }
    else if (isCapped)
    {
        // Half way round, and there it stays
        constexpr float FLIPPING = 12.0f; // Radians per second
        constexpr float OVER = glm::pi<float>();
        m_rollPace = FLIPPING;
        const float goal = m_rolled > OVER + 0.01f ? TAU + OVER : OVER;
        m_rolled = std::min(m_rolled + FLIPPING * dt, goal);
        if (m_rolled >= TAU) m_rolled -= TAU;
    }
    else if (m_rolled > 0.0f)
    {
        m_rollPace = std::max(m_rollPace, GETTING_UP);
        m_rolled  += m_rollPace * dt;
        if (m_rolled >= TAU) m_rolled = m_rollPace = 0.0f;
    }

    if (ball.seat)
    {
        m_facing  = ball.attitude;
        m_turning = 0.0f;
        return;
    }
    // While the ball tumbles, it faces where it goes
    constexpr float UPRIGHT = 0.9f, DRIFTS = 1.5f, FOLLOWING = 22.0f; // Height of its up direction, metres per second, per second
    const bool isUpright = (ball.attitude * UP).y > UPRIGHT;
    const glm::quat goal = isRolling || turnsOver ? Heading::facing(speed > DRIFTS ? Heading::flat(ball.velocity) / speed : Heading::of(m_facing))
                         : isUpright ? ball.attitude : Heading::facing(ball.heading);
    const glm::vec2 before = Heading::of(m_facing);
    m_facing = glm::normalize(glm::slerp(m_facing, goal, share(FOLLOWING, dt)));
    const float turned = wrapped(yawOf(Heading::of(m_facing)) - yawOf(before)) / std::max(dt, 1.0e-4f);
    m_turning += (turned - m_turning) * share(12.0f, dt);
}

/// Takes its steps, and gives way at the knees after a landing.
void Figure::step(const Ball& ball, float dt)
{
    const glm::vec2 ahead = Heading::of(m_facing), right(-ahead.y, ahead.x), over = Heading::flat(ball.velocity);
    const glm::vec2 pace(glm::dot(over, right), glm::dot(over, ahead)), before = m_pace;
    m_pace += (pace - m_pace) * share(20.0f, dt);
    m_push += ((m_pace - before) / std::max(dt, 1.0e-4f) - m_push) * share(9.0f, dt);

    // Turning on the spot takes steps as well
    constexpr float SHUFFLE = 0.16f, STILL = 0.12f, GOING = 0.6f; // Metres from its middle to its feet, metres per second
    const float speed = glm::length(m_pace), busy = std::max(speed, std::abs(m_turning) * SHUFFLE);
    m_moving += (glm::smoothstep(STILL, GOING, busy) - m_moving) * share(14.0f, dt);

    const float was = m_phase;
    m_phase = m_moving < 0.02f ? 0.0f : m_phase + busy / (settings.stride + settings.strideGain * speed) * dt;
    if (ball.onGround && !ball.rolls && !ball.swims && !ball.seat && !ball.onCap && m_moving > 0.3f)
        for (const bool isLeft : { false, true })
        {
            const float lands = isLeft ? 0.5f : 1.0f;
            if (was < lands && m_phase >= lands)
                m_steps.push_back({ ball.centre - glm::vec3(0.0f, ball.radius, 0.0f), isLeft, std::clamp(0.3f + speed * 0.12f, 0.0f, 1.0f) });
        }
    m_phase = m_phase - std::floor(m_phase);

    // The cap is a spring of its own. Landing on its feet makes it nod as well
    constexpr float CAP_STIFF = 900.0f, CAP_STEADY = 16.0f, NODS = 1.2f;
    const float flat = ball.pressed ? settings.capPressed : 1.0f - NODS * m_sink;
    for (int i = 0; i < 2; ++i)
    {
        const float part = std::min(dt, 0.04f) * 0.5f;
        m_squashPace += (CAP_STIFF * (flat - m_squash) - CAP_STEADY * m_squashPace) * part;
        m_squash      = std::clamp(m_squash + m_squashPace * part, settings.capPressed * 0.9f, 1.35f);
    }

    // Wings and feelers are springs as well
    constexpr float WING_STIFF = 260.0f, WING_STEADY = 19.0f, FEELER_STIFF = 130.0f, FEELER_STEADY = 9.0f;
    const float bent = std::clamp(speed * 0.045f + m_push.y * 0.010f + (ball.glides ? 0.25f : 0.0f), -0.35f, 0.8f) - 0.05f * std::clamp(ball.velocity.y, -6.0f, 6.0f);
    for (int i = 0; i < 2; ++i)
    {
        const float part = std::min(dt, 0.04f) * 0.5f;
        m_wingPace   += (WING_STIFF * ((ball.glides ? 1.0f : 0.0f) - m_wings) - WING_STEADY * m_wingPace) * part;
        m_wings       = std::clamp(m_wings + m_wingPace * part, 0.0f, 1.2f);
        m_feelerPace += (FEELER_STIFF * ((ball.seat ? 0.0f : bent) - m_feelers) - FEELER_STEADY * m_feelerPace) * part;
        m_feelers     = std::clamp(m_feelers + m_feelerPace * part, -0.6f, 1.1f);
    }

    constexpr float STIFF = 260.0f, STEADY = 22.0f, GIVES = 0.32f, HARDEST = 9.0f; // A spring
    if (ball.onGround && !m_wasOnGround && !ball.seat && !ball.onCap)
    {
        m_sinkPace += GIVES * std::clamp(m_fall, 0.0f, HARDEST);
        if (m_fall > 2.0f) m_steps.push_back({ ball.centre - glm::vec3(0.0f, ball.radius, 0.0f), false, 1.0f });
    }
    m_sinkPace += (-STIFF * m_sink - STEADY * m_sinkPace) * std::min(dt, 0.03f);
    m_sink      = std::clamp(m_sink + m_sinkPace * std::min(dt, 0.03f), -0.03f, 0.12f);
}

Figure::Pose Figure::onGround(const Ball& ball, const Height& height, float dt)
{
    const float speed  = glm::length(m_pace);
    const float runs   = glm::smoothstep(0.35f * settings.runs, settings.runs, speed);
    const glm::vec2 way = speed > 0.05f ? m_pace / speed : glm::vec2(0.0f, 1.0f);

    // On a slope the ball touches the ground further up
    constexpr float FURTHEST = 0.16f; // Metres
    const float bottom = ball.centre.y - ball.radius;
    const float ground = height(ball.centre.x, ball.centre.z);
    const float gap    = ball.onGround ? std::clamp(bottom - ground, -0.04f, FURTHEST) : 0.0f;
    m_lowered += (gap - m_lowered) * share(18.0f, dt);

    const float strideLength = settings.stride + settings.strideGain * speed;
    const float stance = std::min(STANCE / strideLength, LONGEST_STANCE);
    const float carried = stance * strideLength;

    // A walker is highest over its foot, and a runner in the air between two steps
    const float beat    = std::cos(2.0f * TAU * (m_phase - 0.5f * stance));
    const float bob     = m_moving * glm::mix(0.010f, -0.026f, runs) * beat;
    const float breath  = std::sin(m_time * 2.1f) * 0.004f * (1.0f - m_moving);
    constexpr float LOWER = 0.15f; // Metres that it crouches
    m_crouch += ((ball.crouches ? 1.0f : 0.0f) - m_crouch) * share(12.0f, dt);
    const float crouch  = 0.014f * m_moving + 0.030f * runs * m_moving + m_sink + LOWER * m_crouch;
    const float body    = m_standing + bob + breath - crouch;

    Pose pose;
    pose.centre = { 0.0f, body - ball.radius - m_lowered, 0.0f };
    const float swing = std::cos(TAU * (m_phase - 0.5f * stance)); // 1 while the right foot is in front
    const float leaning = settings.lean * glm::smoothstep(0.0f, settings.runs, speed) * m_moving;
    pose.lean  = way.y * leaning * (way.y < 0.0f ? 0.5f : 1.0f) + std::clamp(m_push.y * 0.012f, -0.28f, 0.22f) + m_sink * 1.6f + 0.42f * m_crouch;
    pose.tilt  = way.x * leaning * 0.6f + std::clamp(m_push.x * 0.008f, -0.15f, 0.15f)
               - std::clamp(m_turning * speed * 0.012f, -0.20f, 0.20f) + 0.045f * (1.0f - runs) * m_moving * std::sin(TAU * (m_phase - 0.5f * stance));
    pose.twist = 0.10f * m_moving * swing;
    pose.knee  = { 0.25f, 0.1f, -1.0f };

    static const Arm REST  = arm({ 0.30f, -0.90f, -0.06f }, { 0.12f, -1.0f, -0.10f }, { -1.0f, 0.0f, 0.0f }, { 0.5f, -0.3f, 1.0f });
    static const Arm WALKS_FRONT = arm({ 0.22f, -0.78f, -0.42f }, { 0.0f, -0.80f, -0.60f }, { -1.0f, 0.0f, 0.0f }, { 0.5f, -0.3f, 1.0f });
    static const Arm WALKS_BACK  = arm({ 0.26f, -0.80f, 0.42f }, { 0.0f, -0.95f, 0.10f }, { -1.0f, 0.0f, 0.0f }, { 0.5f, -0.3f, 1.0f });
    static const Arm RUNS_FRONT  = arm({ 0.30f, -0.22f, -0.60f }, { -0.15f, 0.60f, -0.75f }, { -1.0f, 0.0f, 0.0f }, { 0.5f, -1.0f, 0.5f });
    static const Arm RUNS_BACK   = arm({ 0.28f, -0.40f, 0.60f }, { 0.0f, -1.0f, -0.35f }, { -1.0f, 0.0f, 0.0f }, { 0.4f, 0.4f, 1.0f });

    const glm::quat upright = m_facing;
    const glm::vec3 middle  = ball.centre + upright * pose.centre;
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        // Arms go against the legs
        const float ahead = 0.5f - 0.5f * side * swing;
        const Arm   going = mixed(mixed(WALKS_BACK, WALKS_FRONT, ahead), mixed(RUNS_BACK, RUNS_FRONT, ahead), runs);
        pose.arms[i] = mixed(REST, going, m_moving);

        const float at = m_phase + (i == 0 ? 0.0f : 0.5f), phase = at - std::floor(at);
        float along, lift = 0.0f, toes;
        if (phase < stance)
        {
            const float done = phase / stance;
            along = 0.5f - done;
            // Rolls from heel to toe
            toes  = glm::mix(0.22f, 0.0f, glm::smoothstep(0.0f, 0.25f, done)) - 0.45f * glm::smoothstep(0.65f, 1.0f, done);
        }
        else
        {
            const float done = (phase - stance) / (1.0f - stance), eased = glm::smoothstep(0.0f, 1.0f, done);
            along = -0.5f + eased - runs * 0.35f * std::sin(glm::pi<float>() * done) * (1.0f - done);
            lift  = glm::mix(0.055f, 0.165f, runs) * std::sin(glm::pi<float>() * std::pow(done, 0.8f));
            toes  = glm::mix(glm::mix(-0.45f, -1.25f, runs * std::sin(glm::pi<float>() * std::min(done * 1.6f, 1.0f))), 0.22f, glm::smoothstep(0.35f, 0.95f, done));
        }
        const float standsAside = 1.15f - 0.25f * runs * m_moving;
        glm::vec3 ankle = ankleAt(standsAside, 0.0f, 0.0f, body);
        ankle.x *= side;
        ankle   += glm::vec3(way.x, 0.0f, -way.y) * (along * carried * m_moving * std::min(speed / 0.4f, 1.0f));
        ankle.y += (lift + 0.045f * std::max(-toes, 0.0f) * (lift > 0.0f ? 0.5f : 1.0f)) * m_moving;

        // On uneven ground each foot has its own height
        const glm::vec3 there = middle + upright * ankle;
        ankle.y += std::clamp(height(there.x, there.z) - (bottom - m_lowered), -0.14f, 0.18f) * (ball.onGround ? 1.0f : 0.0f);
        pose.legs[i] = { ankle, toes * m_moving * (way.y < -0.3f ? 0.3f : 1.0f), 0.18f * side - 0.5f * way.x * m_moving * (way.y < -0.3f ? -1.0f : 1.0f) };
    }
    return pose;
}

Figure::Pose Figure::inAir(const Ball& ball) const
{
    static const Arm UP_HIGH = arm({ 0.60f, 0.72f, -0.22f }, { 0.4f, 1.0f, -0.1f }, { 0.0f, 0.0f, -1.0f }, { 1.0f, -0.4f, 0.4f });
    static const Arm SPREAD  = arm({ 0.88f, 0.26f, -0.10f }, { 1.0f, 0.35f, 0.0f }, { 0.0f, -0.6f, -1.0f }, { 0.3f, -1.0f, 0.4f });
    const float falls = glm::smoothstep(2.5f, -3.5f, ball.velocity.y);
    const float far   = glm::smoothstep(-7.0f, -12.0f, ball.velocity.y); // Then it paddles in the air
    const float speed = glm::smoothstep(0.0f, settings.runs, glm::length(m_pace));

    Pose pose;
    const float body = m_standing;
    pose.centre = { 0.0f, body - ball.radius, 0.0f };
    pose.lean   = glm::mix(-0.10f, 0.12f, falls) * (0.4f + 0.6f * speed);
    pose.knee   = { 0.25f, 0.1f, -1.0f };
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        pose.arms[i] = mixed(UP_HIGH, SPREAD, falls);
        const float turn = m_time * 15.0f + (i == 0 ? 0.0f : glm::pi<float>());
        pose.arms[i].wrist += far * glm::vec3(0.0f, 0.28f * std::sin(turn), 0.28f * std::cos(turn));

        // One knee up as it leaps, and both feet down before it lands
        const glm::vec3 rises = i == 0 ? ankleAt(1.2f, -0.45f, 0.40f, body) : ankleAt(1.0f, 0.50f, 0.95f, body);
        const glm::vec3 drops = i == 0 ? ankleAt(1.35f, -0.10f, 0.16f, body) : ankleAt(1.35f, 0.30f, 0.26f, body);
        pose.legs[i].ankle = mirrored(glm::mix(rises, drops, falls), side);
        pose.legs[i].toes  = glm::mix(i == 0 ? -0.75f : 0.10f, i == 0 ? -0.35f : 0.05f, falls);
        pose.legs[i].out   = 0.18f * side;
    }
    return pose;
}

Figure::Pose Figure::rolling() const
{
    // Everything pulled in, hands on its shins
    Pose pose;
    pose.centre = { 0.0f, 0.0f, 0.0f }; // place() knows how high it is
    pose.knee   = { 0.9f, 0.7f, 0.6f };
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        pose.arms[i] = arm({ -0.42f, -0.22f, -0.86f }, { -1.0f, -0.3f, -0.25f }, { 0.0f, 0.0f, 1.0f }, { 1.0f, -0.2f, -0.3f });
        pose.legs[i].ankle = { 0.105f * side, -0.225f, -0.175f };
        pose.legs[i].toes  = 0.85f;
        pose.legs[i].out   = 0.05f * side;
    }
    return pose;
}

Figure::Pose Figure::capped(const Ball& ball) const
{
    // Upside down, with everything stuck out to keep its balance. place() turns it over
    Pose pose;
    const float up = m_frame.joints[Cap].y - m_frame.joints[Body].y + settings.capHeight * m_squash;
    pose.centre = { 0.0f, up - ball.radius - m_lowered, 0.0f };
    pose.knee   = { 0.5f, 0.1f, -1.0f };
    const float swings = std::clamp(1.0f - m_squash, -0.3f, 0.45f); // Arms and legs lag behind the cap
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        pose.arms[i] = arm({ 0.85f, 0.12f - 0.5f * swings, -0.10f }, { 0.9f, 0.4f - swings, -0.1f }, { 0.0f, 0.0f, -1.0f }, { 1.0f, -0.5f, 0.3f });
        pose.legs[i].ankle = mirrored(ankleAt(1.5f, 0.10f, 0.22f + 0.7f * std::max(swings, 0.0f), m_standing), side);
        pose.legs[i].toes  = 0.17f - 0.8f * swings;
        pose.legs[i].out   = 0.18f * side;
    }
    return pose;
}

Figure::Pose Figure::gliding(const Ball& ball) const
{
    // On its belly, arms out like a child that plays aeroplane, and legs trailing
    const float speed = glm::smoothstep(1.0f, 8.0f, glm::length(m_pace));
    const float bank  = std::clamp(m_push.x * 0.045f, -0.55f, 0.55f), sway = std::sin(m_time * 2.6f);
    Pose pose;
    pose.centre = { 0.0f, m_standing - ball.radius + 0.02f * sway, 0.0f };
    pose.lean   = glm::mix(0.12f, 0.62f, speed);
    pose.tilt   = bank;
    pose.knee   = { 0.1f, 0.3f, -1.0f };
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        pose.arms[i] = arm({ 0.92f, 0.28f + 0.06f * sway - 0.25f * side * bank, -0.05f }, { 1.0f, 0.22f, -0.05f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, -0.4f, 1.0f });
        const float kick = 0.05f * std::sin(m_time * 3.4f + (i == 0 ? 0.0f : 2.2f));
        const glm::vec3 hangs = ankleAt(1.15f, i == 0 ? -0.10f : 0.10f, 0.12f + (i == 0 ? 0.10f : 0.0f) + kick, m_standing);
        const glm::vec3 trails = ankleAt(1.05f, i == 0 ? -0.80f : -0.66f, (i == 0 ? 0.62f : 0.42f) + kick, m_standing);
        pose.legs[i].ankle = mirrored(glm::mix(hangs, trails, speed), side);
        pose.legs[i].toes  = glm::mix(-0.45f, i == 0 ? -1.05f : -0.95f, speed);
        pose.legs[i].out   = 0.10f * side;
    }
    return pose;
}

void Figure::placeWings(const glm::vec3& centre, const glm::quat& leans)
{
    const glm::vec3 behind(0.0f, 0.60f, 0.80f), top(0.0f, 0.80f, -0.60f); // Of the shell, from the middle of the body
    constexpr float ASIDE = glm::radians(54.0f), UPWARDS = glm::radians(30.0f), FOLDED = 1.1f; // Radians
    constexpr float BEATS = 11.0f, WIDE = 0.30f, FROM = 0.12f; // Per second, radians, share of the way the cases open
    const float beat = std::sin(m_time * BEATS * TAU), open = std::clamp(m_wings, 0.0f, 1.0f);
    const float out  = glm::smoothstep(FROM, 0.8f, open);
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        const auto at = [&](Part part, const glm::quat& turn, const glm::vec3& moved, float scale)
        {
            const Part own = static_cast<Part>(part + i);
            m_joints[own] = { centre + leans * (m_frame.joints[own] - m_frame.joints[Body] + moved), leans * turn, scale };
        };
        at(CaseR, glm::angleAxis(side * (ASIDE * m_wings + 0.03f * beat * open), behind) * glm::angleAxis(-UPWARDS * m_wings, RIGHT), (top * 0.02f + behind * 0.05f) * m_radius * m_wings, 1.0f);
        // The thin ones unfold from below the cases, and beat too quickly to follow
        at(WingR, glm::angleAxis(side * WIDE * beat * out, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(-side * FOLDED * (1.0f - out), UP), glm::vec3(0.0f), out);
        at(FeelerR, noseUp(m_feelers) * glm::angleAxis(side * 0.05f * std::sin(m_time * 1.7f + i), glm::vec3(0.0f, 0.0f, 1.0f)), glm::vec3(0.0f), 1.0f);
    }
}

Figure::Pose Figure::swimming(const Ball& ball) const
{
    // A crawl when it goes somewhere. Otherwise it treads water
    constexpr float STROKES = 1.4f, KICKS = 2.6f, TREADS = 0.8f; // Per second
    const float speed = glm::smoothstep(0.3f, 1.6f, glm::length(m_pace));
    Pose pose;
    pose.centre = { 0.0f, glm::mix(-0.07f, 0.0f, speed), 0.0f };
    pose.lean   = glm::mix(0.05f, 0.34f, speed);
    if (ball.dives) pose.lean += speed * 0.75f + std::clamp(-0.3f * ball.velocity.y, -0.5f, 0.8f); // Flat, with its head where it goes
    pose.knee   = { 0.4f, 0.0f, -1.0f };
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f, half = i == 0 ? 0.0f : glm::pi<float>();
        const float stroke = m_time * STROKES * TAU + half, tread = m_time * TREADS * TAU;
        // Forwards above the water, and back below it
        const Arm crawl = { { 0.38f, 0.10f - 0.62f * std::sin(stroke), -0.25f - 0.72f * std::cos(stroke) },
                            glm::normalize(glm::vec3(0.0f, -std::sin(stroke) * 0.5f - 0.3f, -1.0f)), { 0.0f, -1.0f, 0.0f }, { 1.0f, 0.5f, 0.2f } };
        const Arm sculls = { { 0.80f + 0.12f * std::sin(tread), -0.18f, -0.35f - 0.22f * std::cos(tread) },
                             glm::normalize(glm::vec3(0.8f, 0.0f, -0.6f)), { 0.0f, -1.0f, 0.0f }, { 0.4f, -1.0f, 0.5f } };
        pose.arms[i] = mixed(sculls, crawl, speed);

        const float kick = std::sin(m_time * KICKS * TAU + half), pedal = m_time * TREADS * 1.5f * TAU + half;
        const glm::vec3 kicks  = { 0.11f, -0.30f + 0.09f * kick, 0.36f };
        const glm::vec3 pedals = { 0.13f, -0.43f + 0.05f * std::sin(pedal), -0.03f + 0.10f * std::cos(pedal) };
        pose.legs[i].ankle = mirrored(glm::mix(pedals, kicks, speed), side);
        pose.legs[i].toes  = glm::mix(-0.35f, -1.15f + 0.2f * kick, speed);
        pose.legs[i].out   = 0.10f * side;
    }
    return pose;
}

Figure::Pose Figure::sitting(const Ball& ball) const
{
    // Feet in front and knees up, inside the round bowl of the seat
    constexpr float FORWARDS = 0.05f; // Metres
    const glm::vec3 ANKLE(0.115f, 0.145f, -0.17f); // From the bottom of the seat, where its shoes do not go through it
    const glm::quat back = glm::inverse(ball.attitude);
    const glm::vec3 seat = back * (ball.seat->place - ball.centre);

    Pose pose;
    pose.knee = { 0.35f, 1.0f, -0.5f };
    // Leans and moves up until its hands get there
    float nearer = 0.0f;
    const glm::vec3 grip = back * (ball.seat->grips[0] - ball.centre), other = back * (ball.seat->grips[1] - ball.centre);
    const glm::vec3 holds = 0.5f * (grip + mirrored(other, -1.0f)); // As it would be if the wheel were straight
    for (; nearer < 0.17f; nearer += 0.01f)
    {
        const glm::vec3 shoulder = seat + glm::vec3(0.0f, settings.seated, -FORWARDS - nearer) + m_frame.joints[ArmR] - m_frame.joints[Body];
        if (glm::distance(shoulder, holds) < (m_arm.x + m_arm.y) * 0.95f) break;
    }
    pose.centre = seat + glm::vec3(0.0f, settings.seated, -FORWARDS - nearer);
    pose.lean   = 0.07f + 0.6f * nearer;
    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        pose.arms[i] = arm({ 0.3f, -0.4f, -0.7f }, { 0.0f, 0.6f, -0.6f }, { -0.4f, -1.0f, -0.2f }, { 1.0f, -0.6f, 0.5f }); // place() takes the hands to the grips
        pose.legs[i].ankle = seat + mirrored(ANKLE, side) - pose.centre;
        pose.legs[i].toes  = 0.55f;
        pose.legs[i].out   = 0.06f * side;
    }
    return pose;
}

void Figure::place(const Pose& pose, const Ball& ball)
{
    float all = 0.0f;
    for (const float share : m_share) all += share;
    const float curled = glm::smoothstep(0.0f, 1.0f, m_share[Rolling] / all), sits = m_share[Sitting] / all;
    const auto& rest = m_frame.joints;

    // As a ball it is smaller than the one that the physics rolls
    const glm::quat over = m_facing * noseUp(-m_rolled);
    glm::vec3 middle = ball.centre + m_facing * pose.centre;
    middle.y += (settings.rollRadius - ball.radius - m_lowered) * m_share[Rolling] / all;

    const glm::quat leans = over * glm::angleAxis(pose.twist, UP) * glm::angleAxis(-pose.tilt, glm::vec3(0.0f, 0.0f, 1.0f)) * noseUp(-pose.lean);
    const glm::vec3 hips(0.0f, -m_hipDown, 0.0f); // It leans from there
    const glm::vec3 centre = middle + over * hips - leans * hips;

    const auto set = [&](Part part, const glm::vec3& at, const glm::quat& turn, bool isShown = true) { m_joints[part] = { at, turn, isShown ? 1.0f : 0.0f }; };
    set(Body, centre, leans);
    placeWings(centre, leans);
    set(Hair, centre, leans, curled <= 0.5f);
    set(HairFlat, centre, leans, curled > 0.5f);
    // What it loses in height it gains in width
    const float wide = 1.0f / std::sqrt(m_squash);
    m_joints[Cap] = { centre + leans * (rest[Cap] - rest[Body]), leans * glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f)), wide, m_squash / wide };

    for (int i = 0; i < 2; ++i)
    {
        const float side = i == 0 ? 1.0f : -1.0f;
        const auto  part = [&](Part right) { return static_cast<Part>(right + i); };

        const Arm& arm = pose.arms[i];
        const glm::vec3 shoulder = centre + leans * (rest[part(ArmR)] - rest[Body]);
        glm::vec3 wrist = shoulder + leans * (mirrored(arm.wrist, side) * (m_arm.x + m_arm.y));
        glm::vec3 way   = leans * mirrored(arm.way, side);
        if (ball.seat && sits > 0.0f)
        {
            constexpr float PALM = 0.077f; // Metres from the wrist
            const glm::vec3 towards = glm::normalize(ball.seat->ways[i]);
            wrist = glm::mix(wrist, ball.seat->grips[i] - towards * PALM, sits);
            way   = glm::mix(way, towards, sits);
        }
        if (glm::length(way) < 1.0e-3f) way = leans * -UP;
        const glm::vec3 out = leans * mirrored(arm.elbow, side);
        const auto [elbow, hand] = reaching(m_arm, shoulder, wrist, out);
        set(part(ArmR), shoulder, pointing(elbow - shoulder, out));
        set(part(ForeR), elbow, pointing(hand - elbow, out));
        // At rest the palms face each other, and the thumbs ahead
        const glm::vec3 palm = leans * mirrored(arm.palm, side);
        const glm::quat grasp = pointing(way, glm::cross(palm, glm::normalize(way)) * -side);
        const bool isFist = sits > 0.5f || curled > 0.5f || (m_share[Ground] > 0.5f * all && m_moving > 0.5f && glm::length(m_pace) > 0.6f * settings.runs);
        set(part(HandR), hand, grasp, !isFist);
        set(part(FistR), hand, grasp, isFist);

        const Leg& leg = pose.legs[i];
        const glm::vec3 hip = centre + leans * (rest[part(ThighR)] - rest[Body]);
        const glm::vec3 bends = over * mirrored(pose.knee, side);
        const auto [knee, ankle] = reaching(m_leg, hip, middle + over * leg.ankle, bends);
        const glm::vec3 straight = ankle - hip;
        set(part(ThighR), hip, pointing(knee - hip, bends));
        set(part(ShinR), knee, pointing(ankle - knee, bends));
        set(part(PadR), knee, pointing(straight, knee - 0.5f * (hip + ankle) + bends * 0.03f));
        set(part(FootR), ankle, over * glm::angleAxis(-leg.out, UP) * noseUp(leg.toes));
    }
}
