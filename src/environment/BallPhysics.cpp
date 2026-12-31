#include "environment/BallPhysics.h"
#include "environment/CollisionWorld.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

constexpr float MAX_SPEED     = 30.0f;  // Metres per second; keeps small balls from skipping through things
constexpr float CLOSE         = 0.02f;  // Balls this near count as touching when one wakes the other
constexpr float SLOP          = 0.005f; // Overlap left alone, so that resting contacts stay in contact
constexpr float WAKE_SPEED    = 0.4f;
constexpr float BOUNCE_SPEED  = 0.6f;   // Slower impacts do not bounce, or balls would never settle
constexpr float SLEEP_SPEED   = 0.12f;
constexpr float SLEEP_DELAY   = 0.5f;   // Seconds
constexpr float TUCKED_DRAG   = 0.3f;   // Share of the rolling drag left for a ball that rolls on purpose
constexpr int   MAX_STEPS     = 8;      // Per frame
constexpr int   ITERATIONS    = 8;

} // namespace

int BallPhysics::add(const BallBody& body)
{
    m_bodies.push_back(body);
    m_bodies.back().previous = body.position;
    m_bodies.back().previousOrientation = body.orientation;
    return static_cast<int>(m_bodies.size()) - 1;
}

void BallPhysics::remove(int index)
{
    m_bodies[index] = m_bodies.back();
    m_bodies.pop_back();
    m_awake.clear(); // Holds indices, and is rebuilt by the next step
    m_contacts.clear();
}

void BallPhysics::update(float dt, const GroundQuery& ground, const CollisionWorld& props, const Water* water)
{
    m_splashes.clear();
    if (water)
    {
        // A wave can reach a ball that sleeps on the shore
        constexpr float WAKING_SHARE = 0.2f;
        for (BallBody& body : m_bodies)
        {
            constexpr double AGAIN = 0.5; // Metres from there
            const glm::dvec2 here(body.position.x, body.position.z), moved = here - body.lookedAt;
            if (water->stillAt && glm::dot(moved, moved) > AGAIN * AGAIN)
            {
                body.stillWater = water->stillAt(float(here.x), float(here.y));
                body.lookedAt   = here;
            }
            if (!body.asleep || water->isOutOfReach(body)) continue;
            const Water::Surface surface = water->at(float(body.position.x), float(body.position.z));
            if (submergedShare(body, surface.height) > WAKING_SHARE) wake(body);
        }
    }
    m_unspentTime = std::min(m_unspentTime + dt, MAX_STEPS * STEP);
    while (m_unspentTime >= STEP)
    {
        m_unspentTime -= STEP;
        step(ground, props, water);
    }
}

glm::dvec3 BallPhysics::drawPosition(int index) const
{
    const BallBody& body = m_bodies[index];
    return glm::mix(body.previous, body.position, static_cast<double>(m_unspentTime / STEP));
}

glm::quat BallPhysics::drawOrientation(int index) const
{
    const BallBody& body = m_bodies[index];
    return glm::slerp(body.previousOrientation, body.orientation, m_unspentTime / STEP);
}

void BallPhysics::wake(BallBody& body)
{
    body.asleep    = false;
    body.stillTime = 0.0f;
    body.disturbed = true;
    body.previous  = body.position;
    body.previousOrientation = body.orientation;
}

void BallPhysics::holdAttitude(int index, const glm::quat& attitude, bool softLanding)
{
    BallBody& body = m_bodies[index];
    if (body.asleep) wake(body);
    body.attitude      = attitude;
    body.holdsAttitude = true;
    body.softLanding   = softLanding;
    body.tucked        = false;
}

void BallPhysics::releaseAttitude(int index)
{
    m_bodies[index].holdsAttitude = false;
    m_bodies[index].softLanding   = false;
    m_bodies[index].tucked        = false;
    m_bodies[index].strides       = false;
    m_bodies[index].turning = m_bodies[index].effort = glm::vec3(0.0f);
}

void BallPhysics::tuck(int index)
{
    releaseAttitude(index);
    m_bodies[index].tucked = true;
}

void BallPhysics::setEffort(int index, const glm::vec3& acceleration)
{
    m_bodies[index].effort = acceleration;
}

void BallPhysics::pushOff(int index, const glm::vec3& velocity)
{
    BallBody& body = m_bodies[index];
    if (body.asleep) wake(body);
    body.velocity += velocity;
    body.stillTime = 0.0f;
    body.disturbed = true;
}

void BallPhysics::turnToAttitude(BallBody& body)
{
    // A spring that overshoots a little. Large balls take longer
    constexpr float DAMPING = 0.7f;
    const float pull = glm::clamp(10.0f / std::sqrt(body.radius), 8.0f, 16.0f);

    glm::quat rest = body.attitude * glm::conjugate(body.orientation);
    if (rest.w < 0.0f) rest = -rest; // The short way round
    const glm::vec3 axis(rest.x, rest.y, rest.z);
    const float sine = glm::length(axis);
    const glm::vec3 left = sine > 1e-6f ? axis * (2.0f * std::atan2(sine, rest.w) / sine) : glm::vec3(0.0f);

    body.turning += (left * (pull * pull) - body.turning * (2.0f * DAMPING * pull)) * STEP;
}

void BallPhysics::disturb(const glm::dvec3& centre, float distance)
{
    for (BallBody& body : m_bodies)
    {
        if (body.asleep && glm::distance(body.position, centre) < distance + body.radius) wake(body);
    }
}

float BallPhysics::submergedShare(const BallBody& body, float waterHeight)
{
    const float bottom = static_cast<float>(body.position.y) - body.radius;
    const float depth  = glm::clamp((waterHeight - bottom) / (2.0f * body.radius), 0.0f, 1.0f);
    return depth * depth * (3.0f - 2.0f * depth); // Of a ball
}

void BallPhysics::stayAfloat(BallBody& body, const Water::Surface& water)
{
    const bool wasDry = body.submerged <= 0.0f;
    body.submerged = submergedShare(body, water.height);
    if (body.submerged <= 0.0f) return;

    constexpr float SPLASH_SPEED = 0.8f;
    const float     falling      = water.velocity.y - body.velocity.y;
    if (wasDry && falling > SPLASH_SPEED)
        m_splashes.push_back({ { body.position.x, water.height, body.position.z }, body.radius, falling });

    constexpr float STILL_SHARE = 0.1f; // Balls may sleep with their feet wet
    if (body.submerged > STILL_SHARE) body.restless = true;

    // Water pushes at right angles to its surface, which also makes balls slide down waves
    body.velocity += water.normal * (settings.gravity * body.submerged / settings.density * STEP);

    // It carries them along, and stops small ones sooner than large ones
    constexpr float DRAG = 3.0f, FAST_DRAG = 0.8f, SPIN_DRAG = 10.0f; // Per second
    const glm::vec3 slip = body.velocity - water.velocity;
    body.stirring = glm::length(slip);
    body.stirred += body.stirring * STEP;
    const float     drag = body.submerged * (DRAG + FAST_DRAG * glm::length(slip) / body.radius) * STEP;
    body.velocity -= slip * (drag / (1.0f + drag));
    body.spin     /= 1.0f + body.submerged * SPIN_DRAG * STEP;

    // Their weight sits low, so that they float upright, leaning with the waves
    constexpr float RIGHTING = 30.0f, LEAN = 0.7f;
    const glm::vec3 up     = body.orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 wanted = glm::normalize(glm::mix(glm::vec3(0.0f, 1.0f, 0.0f), water.normal, LEAN));
    glm::vec3 tip = glm::cross(up, wanted);
    if (glm::dot(up, wanted) < 0.0f) // Upside down it would otherwise balance
        tip = glm::length(tip) > 0.01f ? glm::normalize(tip) : body.orientation * glm::vec3(1.0f, 0.0f, 0.0f);
    body.spin += tip * (body.submerged * RIGHTING / std::max(body.radius, 0.3f) * STEP);
}

void BallPhysics::step(const GroundQuery& ground, const CollisionWorld& props, const Water* water)
{
    m_awake.clear();
    m_contacts.clear();
    for (int i = 0; i < static_cast<int>(m_bodies.size()); ++i)
    {
        BallBody& body = m_bodies[i];
        if (body.asleep) continue;

        body.previous = body.position;
        body.previousOrientation = body.orientation;
        body.restless = body.supported = false;
        body.velocity.y -= settings.gravity * STEP;
        if (!water || water->isOutOfReach(body)) body.submerged = 0.0f;
        else
            stayAfloat(body, water->at(float(body.position.x), float(body.position.z)));
        if (body.effort != glm::vec3(0.0f))
        {
            constexpr float STEADYING = 4.0f; // Per second. In the air nothing else would stop a spin
            body.velocity += body.effort * STEP;
            body.spin     *= 1.0f - STEADYING * STEP;
        }
        const float speed = glm::length(body.velocity);
        if (speed > MAX_SPEED) body.velocity *= MAX_SPEED / speed;
        if (body.holdsAttitude) turnToAttitude(body);
        m_awake.push_back(i);
    }
    if (m_awake.empty()) return;

    for (const int i : m_awake) findContacts(i, ground, props);

    wakeTouched();
    solveVelocities();
    move();
    updateSleep();
}

void BallPhysics::findContacts(int index, const GroundQuery& ground, const CollisionWorld& props)
{
    const BallBody&  body = m_bodies[index];
    const glm::vec3 world(body.position);

    // Terrain or a platform, taken as flat around the point below the ball
    const std::optional<Ground> stand = platform ? platform(world) : std::nullopt;
    const Ground below = stand ? *stand : ground(world.x, world.z);
    const float groundDepth = body.radius - (static_cast<float>(body.position.y) - below.height) * below.normal.y;
    if (groundDepth > 0.0f) m_contacts.push_back({ index, -1, below.normal, groundDepth, body.radius });

    props.forEachPropContact(world, body.radius, [&](const glm::vec3& normal, float depth, float speed)
    {
        Contact contact{ index, -1, normal, depth, body.radius };
        contact.approach = speed;
        m_contacts.push_back(contact);
    }, CollisionWorld::Props::Upright);

    props.forEachPropContact(world, body.radius, [&](const glm::vec3& normal, float depth, float)
    {
        if (depth <= 0.0f) return;
        Contact contact{ index, -1, normal, depth, body.radius };
        constexpr float SIDE = 0.5f; // Height of the normal. Rubbing along a side would take the height out of a jump
        contact.slippery = body.holdsAttitude && normal.y < SIDE;
        m_contacts.push_back(contact);
    }, CollisionWorld::Props::Boulders);

    // There are only a few, so every pair is looked at
    for (int i = 0; i < static_cast<int>(m_bodies.size()); ++i)
    {
        const BallBody& other = m_bodies[i];
        if (i == index || (!other.asleep && i < index)) continue; // Those that are awake report it themselves

        const glm::vec3 offset(body.position - other.position);
        const float distance = glm::length(offset), reach = body.radius + other.radius;
        if (distance >= reach + CLOSE) continue;
        const glm::vec3 normal = distance > 0.0f ? offset / distance : glm::vec3(0.0f, 1.0f, 0.0f);
        m_contacts.push_back({ index, i, normal, reach - distance, body.radius, other.radius });
    }
}

void BallPhysics::wakeTouched()
{
    for (const Contact& c : m_contacts)
    {
        if (c.b < 0 || !m_bodies[c.b].asleep) continue;

        const BallBody& mover = m_bodies[c.a];
        // Any quick movement counts, as a ball leaving may be what held the other one up
        if (!mover.disturbed && glm::length(mover.velocity) < WAKE_SPEED) continue;

        BallBody& sleeper = m_bodies[c.b];
        wake(sleeper);
    }
    for (const int i : m_awake) m_bodies[i].disturbed = false; // The newly woken get their turn next step
}

float BallPhysics::movableInverseMass(int index) const
{
    if (index < 0) return 0.0f;
    const BallBody& body = m_bodies[index];
    return body.asleep ? 0.0f : body.inverseMass;
}

float BallPhysics::movableInverseInertia(int index) const
{
    if (index < 0) return 0.0f;
    const float radius = m_bodies[index].radius;
    return movableInverseMass(index) * 2.5f / (radius * radius); // A solid ball
}

void BallPhysics::solveVelocities()
{
    std::erase_if(m_contacts, [](const Contact& c) { return c.depth <= 0.0f; });

    const auto relativeVelocity = [&](const Contact& c)
    {
        return c.b < 0 ? m_bodies[c.a].velocity : m_bodies[c.a].velocity - m_bodies[c.b].velocity;
    };

    for (Contact& c : m_contacts)
    {
        constexpr float BELOW = 0.5f; // Contacts up to 60 degrees off straight down can carry a ball
        BallBody* lands = nullptr;
        if (c.normal.y > BELOW)                    lands = &m_bodies[c.a];
        else if (c.b >= 0 && c.normal.y < -BELOW) lands = &m_bodies[c.b];
        if (lands) lands->supported = true;

        const float approach = c.approach - glm::dot(relativeVelocity(c), c.normal);
        const bool  bounces  = approach > BOUNCE_SPEED && !(lands && lands->softLanding);
        c.bounce = c.approach + (bounces ? approach * settings.bounciness : 0.0f);
    }

    const auto shortened = [](const glm::vec3& v, float longest)
    {
        const float length = glm::length(v);
        return length > longest ? v * (longest / length) : v;
    };

    // Settling one contact disturbs its neighbours, so go round a few times
    for (int iteration = 0; iteration < ITERATIONS; ++iteration)
    {
        for (Contact& c : m_contacts)
        {
            BallBody& a = m_bodies[c.a];
            BallBody* b = c.b < 0 ? nullptr : &m_bodies[c.b];
            const float massA = movableInverseMass(c.a),    massB = movableInverseMass(c.b);
            const float turnA = movableInverseInertia(c.a), turnB = movableInverseInertia(c.b);

            // Push apart. Contacts push but never pull
            const float wanted = c.bounce - glm::dot(relativeVelocity(c), c.normal);
            const float total  = std::max(c.impulse + wanted / (massA + massB), 0.0f);
            const glm::vec3 push = c.normal * (total - c.impulse);
            c.impulse = total;
            a.velocity += push * massA;
            if (b) b->velocity -= push * massB;
            if (c.slippery || (!b && a.strides)) continue;

            // Friction works on the surfaces where they touch, so it turns sliding into rolling
            glm::vec3 slip = relativeVelocity(c) - glm::cross(a.spin, c.normal) * c.armA;
            if (b) slip -= glm::cross(b->spin, c.normal) * c.armB;
            slip -= c.normal * glm::dot(slip, c.normal);
            const float yielding = massA + massB + turnA * c.armA * c.armA + turnB * c.armB * c.armB;
            const glm::vec3 friction = shortened(c.friction - slip / yielding, settings.grip * c.impulse);
            const glm::vec3 rub = friction - c.friction;
            c.friction = friction;
            a.velocity += rub * massA;
            a.spin     -= glm::cross(c.normal, rub) * (c.armA * turnA);
            if (b)
            {
                b->velocity -= rub * massB;
                b->spin     -= glm::cross(c.normal, rub) * (c.armB * turnB);
            }

            // Soft ground resists rolling, or balls would never stop. One that holds its attitude digs in
            const bool  digsIn   = a.holdsAttitude || (b && b->holdsAttitude);
            const float rollDrag = digsIn   ? std::max(settings.grip, settings.rollDrag)
                                 : a.tucked ? settings.rollDrag * TUCKED_DRAG : settings.rollDrag;
            const glm::vec3 turning = b ? a.spin - b->spin : a.spin;
            const glm::vec3 drag = shortened(c.drag - turning / (turnA + turnB),
                                             rollDrag * c.impulse * c.armA);
            const glm::vec3 twist = drag - c.drag;
            c.drag = drag;
            a.spin += twist * turnA;
            if (b) b->spin -= twist * turnB;
        }
    }
}

void BallPhysics::move()
{
    for (const int i : m_awake)
    {
        BallBody& body = m_bodies[i];
        body.position += glm::dvec3(body.velocity * STEP);

        const glm::vec3 rotation = body.spin + body.turning;
        const float speed = glm::length(rotation);
        if (speed > 0.0f)
            body.orientation = glm::normalize(glm::angleAxis(speed * STEP, rotation / speed) * body.orientation);
    }

    // Ease overlaps apart directly, without adding speed
    constexpr float SHARE = 0.25f;
    for (const Contact& c : m_contacts)
    {
        if (c.depth <= SLOP) continue;
        const float massA = movableInverseMass(c.a), massB = movableInverseMass(c.b);
        const glm::vec3 correction = c.normal * ((c.depth - SLOP) * SHARE / (massA + massB));
        m_bodies[c.a].position += glm::dvec3(correction * massA);
        if (c.b >= 0) m_bodies[c.b].position -= glm::dvec3(correction * massB);
    }
}

void BallPhysics::updateSleep()
{
    for (const int i : m_awake)
    {
        BallBody& body = m_bodies[i];
        const bool still = glm::length(body.velocity) < SLEEP_SPEED
                        && glm::length(body.spin + body.turning) * body.radius < SLEEP_SPEED;
        body.stillTime = still ? body.stillTime + STEP : 0.0f;
    }

    // A ball leaning on one that still moves has to wait for it
    for (const Contact& c : m_contacts)
    {
        if (c.b < 0) continue;
        BallBody &a = m_bodies[c.a], &b = m_bodies[c.b];
        if (!b.asleep && b.stillTime == 0.0f) a.restless = true;
        if (a.stillTime == 0.0f) b.restless = true;
    }

    for (const int i : m_awake)
    {
        BallBody& body = m_bodies[i];
        if (body.stillTime < SLEEP_DELAY || body.restless || body.holdsAttitude) continue;
        body.asleep   = true;
        body.velocity = body.spin = glm::vec3(0.0f);
        body.previous = body.position;
        body.previousOrientation = body.orientation;
    }
}
