#include "environment/CharacterControl.h"
#include "environment/Heading.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace Heading;

namespace {

constexpr float FORGIVING = 0.12f; // Seconds that a jump may be asked for too early, or come too late
constexpr float LEAVING   = 0.1f;  // Seconds it takes a kick to lift the orb off the ground

/// Moves a value towards another by no more than a given distance.
glm::vec2 towards(glm::vec2 from, glm::vec2 to, float most)
{
    const glm::vec2 left     = to - from;
    const float     distance = glm::length(left);
    return distance > most ? from + left * (most / distance) : to;
}

/// Changes speed over the ground only.
void setPace(OrbPhysics& physics, int index, glm::vec2 pace)
{
    const glm::vec3& now = physics.bodies()[index].velocity;
    physics.pushOff(index, { pace.x - now.x, 0.0f, pace.y - now.z });
}

} // namespace

void CharacterControl::reset(glm::vec2 heading)
{
    const Settings kept = settings;
    *this     = CharacterControl{};
    settings  = kept;
    m_heading = heading;
}

void CharacterControl::jump(OrbPhysics& physics, int index, float upwards)
{
    physics.pushOff(index, { 0.0f, upwards - physics.bodies()[index].velocity.y, 0.0f });
    m_sincePush  = 0.0f;
    m_sinceAsked = LONG_AGO;
    m_isJumping  = m_hasHopped = true;
    m_isHopping  = false;
}

void CharacterControl::update(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground,
                              const OrbPhysics::Water::Surface& water, float dt)
{
    OrbBody& body = physics.bodies()[index];

    m_hasHopped   = false;
    m_sincePush  += dt;
    m_sinceAsked  = wish.jump && !m_jumpWasHeld ? 0.0f : m_sinceAsked + dt;
    m_jumpWasHeld = wish.jump;
    m_sinceGround = body.supported ? 0.0f : m_sinceGround + dt;

    // Waves come and go, so it takes more to start swimming than to keep at it
    constexpr float AFLOAT = 0.25f, AGROUND = 0.1f; // Share of its volume under water
    constexpr float STANDING = 0.15f;               // Seconds
    // A diver may touch the bottom, and is one until it comes up
    constexpr float UNDER = 0.97f; // Share of its volume
    const bool wasDiving = m_isDiving;
    m_isSwimming = body.submerged > (m_isSwimming ? AGROUND : AFLOAT) && (m_isDiving || m_sinceGround > (m_isSwimming ? 0.0f : STANDING));
    m_isDiving   = m_isSwimming && (wish.crouch || (m_isDiving && body.submerged > UNDER));
    if (wasDiving && !m_isDiving) physics.setEffort(index, glm::vec3(0.0f));

    if (wish.facing != glm::vec2(0.0f))   m_heading = glm::normalize(wish.facing);
    else if (wish.way != glm::vec2(0.0f)) m_heading = glm::normalize(wish.way);

    // Even a short press gives it one bounce
    const bool rolls = wish.roll && !m_isSwimming && !settings.springs && !settings.glides;
    if (m_isSwimming) m_isOnCap = m_isPressed = false;
    else if (settings.springs && !m_isOnCap && wish.roll && !m_rollWasHeld) flip(physics, index);
    else if (m_isOnCap && m_hasSprung && !m_isPressed && !wish.roll) m_isOnCap = false;
    if (settings.glides)
    {
        // From the ground it takes a leap first. It does not have to wait for the top of that
        constexpr float OPENING = 0.15f; // Seconds
        const bool leaps = wish.roll && !m_rollWasHeld && !m_isSwimming && m_sinceGround < FORGIVING && m_sincePush > LEAVING;
        if (leaps)
        {
            jump(physics, index, settings.leapKick);
            m_isJumping = false; // Letting go only closes the wings
        }
        m_isGliding = wish.roll && !m_isSwimming && !leaps && !body.supported && m_sinceGround > OPENING;
    }
    m_rollWasHeld = wish.roll && !m_isSwimming;
    if (rolls && !m_isRolling)
    {
        physics.tuck(index);
        m_startsRoll = true;
    }
    m_isRolling = rolls;
    m_isCrouching = wish.crouch && !m_isSwimming && !rolls && !m_isOnCap && (isOnGround() || m_isHopping);
    m_pace = m_isCrouching ? settings.crouched : wish.run ? settings.runFaster : 1.0f;

    if (!rolls)
    {
        // Gets up and stays up, without the spin that is left from rolling
        constexpr float STEADYING = 10.0f; // Per second
        body.spin *= std::exp(-STEADYING * dt);
    }

    if (m_isDiving) dive(physics, index, wish, water, dt);
    else if (m_isSwimming) swim(physics, index, wish, water, dt);
    else
    {
        m_afloat = 0.0f;
        if (settings.walks)
        {
            if (m_isGliding)    glide(physics, index, wish, dt);
            else if (rolls)     tumble(physics, index, wish, ground, dt);
            else if (m_isOnCap) spring(physics, index, wish, ground, dt);
            else                walk(physics, index, wish, ground, dt);
        }
        else if (rolls) roll(physics, index, wish, dt);
        else            hop(physics, index, wish, ground, dt);

        // Hopping counts as walking, so there is no need to wait for the next landing
        constexpr float LONGEST_HOP = 0.6f; // Seconds. After that it is falling
        const bool canJump = m_sinceGround < (m_isHopping ? LONGEST_HOP : FORGIVING);
        if (m_sinceAsked < FORGIVING && canJump && !m_isJumping && !m_isOnCap) jump(physics, index, settings.jumpKick);
    }

    // Letting go of the key early makes for a lower jump
    if (m_isJumping && (!wish.jump || body.velocity.y <= 0.0f))
    {
        constexpr float LEFT = 0.45f; // Share of the speed
        if (body.velocity.y > 0.0f) physics.pushOff(index, { 0.0f, body.velocity.y * (LEFT - 1.0f), 0.0f });
        m_isJumping = false;
    }
}

void CharacterControl::hop(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt)
{
    const OrbBody&  body   = physics.bodies()[index];
    const glm::vec2 pace   = flat(body.velocity);
    const bool      goes   = wish.way != glm::vec2(0.0f);
    const bool      stands = m_sinceGround == 0.0f && m_sincePush > LEAVING;
    physics.holdAttitude(index, facing(m_heading), true);

    if (!stands)
    {
        steerInAir(physics, index, wish, dt);
        return;
    }
    if (!goes)
    {
        constexpr float BRAKING = 12.0f; // Per second
        setPace(physics, index, pace * std::exp(-BRAKING * dt));
        return;
    }

    // Along the slope, and slower where it is steep or the water deep
    const float climb = -glm::dot(flat(ground), wish.way) / std::max(ground.y, 0.2f); // Metres up per metre ahead
    const float speed = std::max(speedUp(body, climb), 0.85f * glm::dot(pace, wish.way));

    const float     upwards = settings.hopKick + speed * (climb > 0.0f ? climb : 0.5f * climb);
    const glm::vec2 ahead   = wish.way * speed;
    physics.pushOff(index, glm::vec3(ahead.x, upwards, ahead.y) - body.velocity);
    m_sincePush = 0.0f;
    m_hasHopped = m_isHopping = true;
}

void CharacterControl::steerInAir(OrbPhysics& physics, int index, const Wish& wish, float dt)
{
    // Faster than it goes by itself, as after a roll, it only loses that speed bit by bit
    constexpr float LETTING_GO = 0.4f; // Share of the grip without a key held
    const glm::vec2 pace    = flat(physics.bodies()[index].velocity);
    const float     fastest = std::max(settings.hopSpeed * m_pace, glm::length(pace) - 0.3f * settings.airGrip * dt);
    const bool      goes    = wish.way != glm::vec2(0.0f);
    setPace(physics, index, towards(pace, wish.way * fastest, settings.airGrip * (goes ? 1.0f : LETTING_GO) * dt));
}

float CharacterControl::speedUp(const OrbBody& body, float climb) const
{
    const float speed = settings.hopSpeed * m_pace * glm::mix(1.0f, 0.45f, glm::clamp(body.submerged / 0.4f, 0.0f, 1.0f));
    return climb > 0.0f ? speed * glm::mix(1.0f / (1.0f + 0.5f * climb), 0.0f, glm::smoothstep(1.0f, 1.8f, climb)) : speed;
}

void CharacterControl::walk(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt)
{
    physics.holdAttitude(index, facing(m_heading), true);
    OrbBody& body = physics.bodies()[index];
    body.strides  = false;
    if (!isOnGround())
    {
        steerInAir(physics, index, wish, dt);
        return;
    }

    const glm::vec2 pace  = flat(body.velocity);
    const float     now   = glm::length(pace);
    const bool      goes  = wish.way != glm::vec2(0.0f);
    const float     climb = goes ? -glm::dot(flat(ground), glm::normalize(wish.way)) / std::max(ground.y, 0.2f) : 0.0f; // Metres up per metre ahead
    const glm::vec2 wanted = goes ? wish.way * speedUp(body, climb) : glm::vec2(0.0f);

    constexpr float STANDING = 0.4f; // Metres per second. Below that it stands on the ground, which holds it
    if (!goes && now < STANDING)
    {
        constexpr float BRAKING = 12.0f; // Per second
        setPace(physics, index, pace * std::exp(-BRAKING * dt));
        return;
    }

    body.strides = true;
    const bool      isFast = now > settings.hopSpeed * m_pace * 1.1f;
    const glm::vec2 next   = towards(pace, wanted, (isFast ? settings.slowing : settings.walkGrip) * dt);
    if (m_sinceGround > 0.0f)
    {
        setPace(physics, index, next);
        return;
    }
    // Along the slope, and lightly straight onto it, so that it does not take off at every bump
    constexpr float ONTO = 0.4f; // Metres per second
    const float rise = -glm::dot(flat(ground), next) / std::max(ground.y, 0.35f);
    physics.pushOff(index, glm::vec3(next.x, std::min(rise, settings.hopSpeed * std::max(m_pace, 1.0f)), next.y) - ground * ONTO - body.velocity);
}

void CharacterControl::tumble(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt)
{
    glm::vec2  pace     = flat(physics.bodies()[index].velocity);
    const bool grounded = m_sinceGround < FORGIVING;
    if (!grounded) return;

    const glm::vec2 course = glm::length(pace) > 1.0f ? glm::normalize(pace) : m_heading;
    if (m_startsRoll)
    {
        m_startsRoll = false;
        const glm::vec2 way = wish.way != glm::vec2(0.0f) ? glm::normalize(wish.way) : course;
        if (glm::dot(pace, way) < settings.rollStart) pace = way * settings.rollStart;
    }

    constexpr float WEIGHT = 9.81f;
    pace += flat(ground) * (ground.y * WEIGHT * settings.rollDownhill * dt);
    if (wish.way != glm::vec2(0.0f))
    {
        // It can lean to either side. On the flat it keeps itself going, but no faster than that
        const glm::vec2 aside = wish.way - course * glm::dot(wish.way, course);
        pace += aside * (settings.rollSteer * dt);
        const float onward = glm::dot(pace, wish.way);
        if (onward < settings.rollSpeed) pace += wish.way * std::min(settings.rollPush * dt, settings.rollSpeed - onward);
    }
    setPace(physics, index, pace);
}

void CharacterControl::flip(OrbPhysics& physics, int index)
{
    m_isOnCap   = true;
    m_hasSprung = m_isPressed = m_isJumping = false;
    m_sinceFlip = m_fall = 0.0f;
    if (!isOnGround()) return;
    physics.pushOff(index, { 0.0f, settings.flipKick - physics.bodies()[index].velocity.y, 0.0f });
    m_sincePush = 0.0f;
}

void CharacterControl::spring(OrbPhysics& physics, int index, const Wish& wish, const glm::vec3& ground, float dt)
{
    constexpr float LEAVING = 0.1f, TURNING_OVER = 0.3f; // Seconds
    physics.holdAttitude(index, facing(m_heading), true); // Only Figure turns it upside down
    OrbBody& body = physics.bodies()[index];
    m_sinceFlip  += dt;
    if (!m_isPressed && (!body.supported || m_sincePush < LEAVING))
    {
        body.strides = false;
        m_fall = std::max(-body.velocity.y, 0.0f);
        steerInAir(physics, index, wish, dt);
        return;
    }
    if (!m_isPressed)
    {
        m_isPressed  = true;
        m_pressedFor = std::min(m_sinceFlip - TURNING_OVER, 0.0f); // It has to be upside down first
        m_carried    = flat(body.velocity);
    }

    constexpr float SLIDES = 0.35f, ONTO = 0.4f; // Share of its speed while the cap is on the ground, metres per second
    m_pressedFor += dt;
    body.strides  = true;
    if (m_pressedFor < settings.springTime)
    {
        const glm::vec2 slides = m_carried * SLIDES;
        const float     rise   = -glm::dot(flat(ground), slides) / std::max(ground.y, 0.35f);
        physics.pushOff(index, glm::vec3(slides.x, rise, slides.y) - ground * ONTO - body.velocity);
        return;
    }

    // Off a cliff it only gets away from the wall
    constexpr float WALL = 0.45f, FIRM = 0.72f, AWAY = 4.0f; // Height of the ground's normal, metres per second
    const float firm = glm::smoothstep(WALL, FIRM, ground.y);
    const float kick = std::clamp(m_fall * settings.springGain, settings.springKick, std::max(settings.springKick, settings.springMost)) * firm;
    const glm::vec2 pace = m_carried + flat(ground) * (AWAY * (1.0f - firm));
    physics.pushOff(index, glm::vec3(pace.x, kick, pace.y) - body.velocity);
    body.strides = m_isPressed = false;
    m_hasSprung  = m_hasHopped = true;
    m_sincePush  = 0.0f;
}

void CharacterControl::glide(OrbPhysics& physics, int index, const Wish& wish, float dt)
{
    physics.holdAttitude(index, facing(m_heading), true);
    OrbBody& body = physics.bodies()[index];
    body.strides  = false;
    m_isJumping   = m_isJumping && body.velocity.y > 0.0f;

    // In a hurry it goes faster, and pays for that with height
    const float hurry = std::max(m_pace, 1.0f), fall = settings.glideFall * hurry * hurry;
    constexpr float CATCHING = 38.0f, GRAVITY = 9.81f; // Metres per second, per second
    if (body.velocity.y < -fall) physics.pushOff(index, { 0.0f, std::min(CATCHING * dt, -fall - body.velocity.y + GRAVITY * 0.5f * dt), 0.0f });

    // Without a hand on it, it slows down to come straight down
    constexpr float SETTLING = 0.5f; // Share of the grip
    const bool goes = wish.way != glm::vec2(0.0f);
    setPace(physics, index, towards(flat(body.velocity), wish.way * settings.glideSpeed * hurry, settings.glideGrip * (goes ? 1.0f : SETTLING) * dt));
}

void CharacterControl::roll(OrbPhysics& physics, int index, const Wish& wish, float dt)
{
    if (wish.way == glm::vec2(0.0f)) return;

    // Already faster than it could get by itself: steer, but do not slow down
    const glm::vec2 pace   = flat(physics.bodies()[index].velocity);
    const float     onward = glm::dot(pace, glm::normalize(wish.way));
    const glm::vec2 wanted = wish.way * std::max(settings.rollSpeed, onward);

    constexpr float IN_THE_AIR = 0.3f; // Share of the push
    const bool grounded = m_sinceGround < FORGIVING;
    setPace(physics, index, towards(pace, wanted, settings.rollPush * (grounded ? 1.0f : IN_THE_AIR) * dt));
}

void CharacterControl::swim(OrbPhysics& physics, int index, const Wish& wish,
                            const OrbPhysics::Water::Surface& water, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    const bool     goes = wish.way != glm::vec2(0.0f);
    m_afloat = goes ? m_afloat + dt : 0.0f;

    // Leans with the waves, and rocks from side to side with every stroke
    constexpr float LEAN = 0.6f, ROCKING = glm::radians(8.0f), STROKES = 1.4f; // Per second
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 lean = glm::normalize(glm::mix(up, water.normal, LEAN));
    const glm::quat tilt = glm::normalize(glm::quat(1.0f + glm::dot(up, lean), glm::cross(up, lean)));
    const glm::quat rock = glm::angleAxis(std::sin(m_afloat * STROKES * glm::two_pi<float>()) * ROCKING, glm::vec3(0.0f, 0.0f, 1.0f));
    physics.holdAttitude(index, tilt * facing(m_heading) * rock);

    if (goes)
    {
        constexpr float FASTER = 1.6f, STRENGTH = 14.0f; // Metres per second, per second. The water holds it back
        const glm::vec2 wanted = flat(water.velocity) + wish.way * settings.swimSpeed * (wish.run || wish.roll ? FASTER : 1.0f);
        setPace(physics, index, towards(flat(body.velocity), wanted, STRENGTH * dt));
    }

    constexpr float KICK = 0.75f, REST = 0.8f; // Share of a jump on land, seconds
    if (m_sinceAsked < FORGIVING && m_sincePush > REST) jump(physics, index, settings.jumpKick * KICK);
}

void CharacterControl::dive(OrbPhysics& physics, int index, const Wish& wish, const OrbPhysics::Water::Surface& water, float dt)
{
    m_afloat    += dt;
    m_isJumping  = false;
    m_sinceAsked = LONG_AGO; // The key takes it up here
    physics.holdAttitude(index, facing(m_heading));

    // It neither sinks nor floats by itself, whatever the water does
    const OrbBody& body = physics.bodies()[index];
    physics.setEffort(index, (glm::vec3(0.0f, 1.0f, 0.0f) - water.normal * (body.submerged / physics.settings.density)) * physics.settings.gravity);

    constexpr float FASTER = 1.6f, STRENGTH = 45.0f; // Times, metres per second, per second. The water holds it back
    const float     faster = wish.run || wish.roll ? FASTER : 1.0f;
    const float     upwards = (static_cast<float>(wish.jump) - static_cast<float>(wish.crouch)) * settings.diveSpeed;
    const glm::vec3 wanted  = glm::vec3(wish.way.x * settings.swimSpeed, upwards, wish.way.y * settings.swimSpeed) * faster;
    const glm::vec3 left    = wanted - body.velocity;
    const float     most    = STRENGTH * dt, away = glm::length(left);
    physics.pushOff(index, away > most ? left * (most / away) : left);
}
