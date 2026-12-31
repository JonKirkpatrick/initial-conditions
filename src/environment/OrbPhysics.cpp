#include "environment/OrbPhysics.h"
#include "environment/CollisionWorld.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <omp.h>
#include <random>

namespace {

constexpr float MAX_SPEED     = 30.0f;  // Metres per second; keeps small orbs from skipping through things
constexpr float CLOSE         = 0.02f;  // Orbs this near count as touching when one wakes the other
constexpr float SLOP          = 0.005f; // Overlap left alone, so that resting contacts stay in contact
constexpr float WAKE_SPEED    = 0.4f;
constexpr float BOUNCE_SPEED  = 0.6f;   // Slower impacts do not bounce, or orbs would never settle
constexpr float SLEEP_SPEED   = 0.12f;
constexpr float SLEEP_DELAY   = 0.5f;   // Seconds
constexpr float TUCKED_DRAG   = 0.3f;   // Share of the rolling drag left for an orb that rolls on purpose
constexpr float PUSH_REACH    = 0.05f;  // Metres. The player stops just short of an orb, and still has to push it
constexpr float PUSH_STRENGTH = 14.0f;  // The weight of an orb of 1 m radius is 9.81
constexpr int   MAX_STEPS     = 8;      // Per frame
constexpr int   ITERATIONS    = 8;
constexpr int   PARALLEL_FROM = 512;    // Bodies; fewer are not worth waking the other threads for

} // namespace

int OrbPhysics::add(const OrbBody& body)
{
    m_bodies.push_back(body);
    m_bodies.back().previous = body.position;
    m_bodies.back().previousOrientation = body.orientation;
    return static_cast<int>(m_bodies.size()) - 1;
}

void OrbPhysics::remove(int index)
{
    m_bodies[index] = m_bodies.back();
    m_bodies.pop_back();
    m_awake.clear(); // Holds indices, and is rebuilt by the next step
    m_contacts.clear();
}

void OrbPhysics::update(float dt, const GroundQuery& ground, const CollisionWorld& props, const Player& player,
                        const Water* water)
{
    m_landings.clear();
    m_splashes.clear();
    if (water)
    {
        // A wave can reach an orb that sleeps on the shore
        constexpr float WAKING_SHARE = 0.2f;
        for (OrbBody& body : m_bodies)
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
        step(ground, props, player, water);
    }
}

glm::dvec3 OrbPhysics::drawPosition(int index) const
{
    const OrbBody& body = m_bodies[index];
    return glm::mix(body.previous, body.position, static_cast<double>(m_unspentTime / STEP));
}

glm::quat OrbPhysics::drawOrientation(int index) const
{
    const OrbBody& body = m_bodies[index];
    return glm::slerp(body.previousOrientation, body.orientation, m_unspentTime / STEP);
}

void OrbPhysics::wake(OrbBody& body)
{
    body.asleep    = false;
    body.stillTime = 0.0f;
    body.disturbed = true;
    body.previous  = body.position;
    body.previousOrientation = body.orientation;
}

void OrbPhysics::holdAttitude(int index, const glm::quat& attitude, bool softLanding)
{
    OrbBody& body = m_bodies[index];
    if (body.asleep) wake(body);
    body.attitude      = attitude;
    body.holdsAttitude = true;
    body.softLanding   = softLanding;
    body.tucked        = false;
}

void OrbPhysics::releaseAttitude(int index)
{
    m_bodies[index].holdsAttitude = false;
    m_bodies[index].softLanding   = false;
    m_bodies[index].tucked        = false;
    m_bodies[index].strides       = false;
    m_bodies[index].turning = m_bodies[index].effort = glm::vec3(0.0f);
}

void OrbPhysics::tuck(int index)
{
    releaseAttitude(index);
    m_bodies[index].tucked = true;
}

void OrbPhysics::setEffort(int index, const glm::vec3& acceleration)
{
    m_bodies[index].effort = acceleration;
}

void OrbPhysics::pushOff(int index, const glm::vec3& velocity)
{
    OrbBody& body = m_bodies[index];
    if (body.asleep) wake(body);
    body.velocity += velocity;
    body.stillTime = 0.0f;
    body.disturbed = true;
}

void OrbPhysics::startle(OrbBody& body, const glm::dvec3& from)
{
    body.startled     = true;
    body.shoved       = false;
    body.startledFrom = from;
}

void OrbPhysics::turnToAttitude(OrbBody& body)
{
    // A spring that overshoots a little. Large orbs take longer
    constexpr float DAMPING = 0.7f;
    const float pull = glm::clamp(10.0f / std::sqrt(body.groundRadius), 8.0f, 16.0f);

    glm::quat rest = body.attitude * glm::conjugate(body.orientation);
    if (rest.w < 0.0f) rest = -rest; // The short way round
    const glm::vec3 axis(rest.x, rest.y, rest.z);
    const float sine = glm::length(axis);
    const glm::vec3 left = sine > 1e-6f ? axis * (2.0f * std::atan2(sine, rest.w) / sine) : glm::vec3(0.0f);

    body.turning += (left * (pull * pull) - body.turning * (2.0f * DAMPING * pull)) * STEP;
}

void OrbPhysics::toss(const glm::dvec3& centre, float distance, float speed)
{
    static std::mt19937 rng(99);
    std::uniform_real_distribution<float> angle(0.0f, glm::two_pi<float>()), strength(0.6f, 1.0f);

    for (OrbBody& body : m_bodies)
    {
        if (glm::distance(body.position, centre) > distance) continue;
        const float a = angle(rng), s = speed * strength(rng);
        body.velocity  = { std::cos(a) * s * 0.5f, s, std::sin(a) * s * 0.5f };
        wake(body);
        startle(body, centre);
        body.holdsAttitude = body.softLanding = body.tucked = body.strides = false;
        body.turning = body.effort = glm::vec3(0.0f);
    }
}

void OrbPhysics::disturb(const glm::dvec3& centre, float distance)
{
    for (OrbBody& body : m_bodies)
    {
        if (body.asleep && glm::distance(body.position, centre) < distance + body.radius) wake(body);
    }
}

OrbPhysics::PlayerGap OrbPhysics::playerGap(const OrbBody& body, const Player& player)
{
    // A capsule, so that nothing can balance on the player's head. It reaches right down to the
    // feet, as CollisionWorld keeps the player as far from small orbs as from large ones
    glm::vec3 offset(body.position - player.feet);
    offset.y -= glm::clamp(offset.y, 0.0f, player.height - player.radius);
    const float distance = glm::length(offset);
    const glm::vec3 normal = distance > 0.0f ? offset / distance : glm::vec3(0.0f, 1.0f, 0.0f);

    // Hair and caps can stick out further than the sphere
    constexpr float FURTHEST = 3.0f; // Radii; no part reaches beyond this
    float reach = body.playerRadius;
    if (distance < body.groundRadius * FURTHEST + player.radius)
        reach = std::max(reach, reachAgainst(body, normal));
    return { normal, reach, reach + player.radius - distance };
}

bool OrbPhysics::isPushed(const OrbBody& body, const Player& player)
{
    if (player.walking == glm::vec2(0.0f)) return false;
    const PlayerGap gap = playerGap(body, player);
    return gap.depth > -PUSH_REACH && glm::dot(player.walking, glm::vec2(gap.normal.x, gap.normal.z)) > 0.0f;
}

float OrbPhysics::submergedShare(const OrbBody& body, float waterHeight)
{
    const float bottom = static_cast<float>(body.position.y) - body.groundRadius;
    const float depth  = glm::clamp((waterHeight - bottom) / (2.0f * body.groundRadius), 0.0f, 1.0f);
    return depth * depth * (3.0f - 2.0f * depth); // Of a ball
}

void OrbPhysics::stayAfloat(OrbBody& body, const Water::Surface& water)
{
    const bool wasDry = body.submerged <= 0.0f;
    body.submerged = submergedShare(body, water.height);
    if (body.submerged <= 0.0f) return;

    constexpr float SPLASH_SPEED = 0.8f;
    const float     falling      = water.velocity.y - body.velocity.y;
    if (wasDry && falling > SPLASH_SPEED)
        m_splashes.push_back({ { body.position.x, water.height, body.position.z }, body.groundRadius, falling });

    constexpr float STILL_SHARE = 0.1f; // Orbs may sleep with their feet wet
    if (body.submerged > STILL_SHARE) body.restless = true;

    // Water pushes at right angles to its surface, which also makes orbs slide down waves
    body.velocity += water.normal * (settings.gravity * body.submerged / settings.density * STEP);

    // It carries them along, and stops small ones sooner than large ones
    constexpr float DRAG = 3.0f, FAST_DRAG = 0.8f, SPIN_DRAG = 10.0f; // Per second
    const glm::vec3 slip = body.velocity - water.velocity;
    body.stirring = glm::length(slip);
    body.stirred += body.stirring * STEP;
    const float     drag = body.submerged * (DRAG + FAST_DRAG * glm::length(slip) / body.groundRadius) * STEP;
    body.velocity -= slip * (drag / (1.0f + drag));
    body.spin     /= 1.0f + body.submerged * SPIN_DRAG * STEP;

    // Their weight sits low, so that they float upright, leaning with the waves
    constexpr float RIGHTING = 30.0f, LEAN = 0.7f;
    const glm::vec3 up     = body.orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 wanted = glm::normalize(glm::mix(glm::vec3(0.0f, 1.0f, 0.0f), water.normal, LEAN));
    glm::vec3 tip = glm::cross(up, wanted);
    if (glm::dot(up, wanted) < 0.0f) // Upside down it would otherwise balance
        tip = glm::length(tip) > 0.01f ? glm::normalize(tip) : body.orientation * glm::vec3(1.0f, 0.0f, 0.0f);
    body.spin += tip * (body.submerged * RIGHTING / std::max(body.groundRadius, 0.3f) * STEP);
}

void OrbPhysics::step(const GroundQuery& ground, const CollisionWorld& props, const Player& player, const Water* water)
{
    m_awake.clear();
    m_contacts.clear();
    for (int i = 0; i < static_cast<int>(m_bodies.size()); ++i)
    {
        OrbBody& body = m_bodies[i];
        if (body.asleep && isPushed(body, player)) wake(body);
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

    buildGrid();

    const int count = static_cast<int>(m_awake.size());
    m_threadContacts.resize(omp_get_max_threads());
    #pragma omp parallel if (count >= PARALLEL_FROM)
    {
        std::vector<Contact>& found = m_threadContacts[omp_get_thread_num()];
        found.clear();
        #pragma omp for schedule(static)
        for (int i = 0; i < count; ++i) findContacts(m_awake[i], ground, props, player, found);
    }
    // Each thread took one run of bodies, so joining the lists restores their order
    for (std::vector<Contact>& found : m_threadContacts)
    {
        m_contacts.insert(m_contacts.end(), found.begin(), found.end());
        found.clear();
    }

    wakeTouched();
    solveVelocities();
    move();
    updateSleep();
}

glm::ivec2 OrbPhysics::cellOf(const glm::vec3& position) const
{
    return { static_cast<int>(std::floor(position.x / m_cellSize)),
             static_cast<int>(std::floor(position.z / m_cellSize)) };
}

std::uint32_t OrbPhysics::bucketOf(glm::ivec2 cell) const
{
    const std::uint32_t hash = static_cast<std::uint32_t>(cell.x) * 73856093u
                             ^ static_cast<std::uint32_t>(cell.y) * 19349663u;
    return hash & static_cast<std::uint32_t>(m_bucketStart.size() - 2);
}

void OrbPhysics::buildGrid()
{
    const int count = static_cast<int>(m_bodies.size());
    float largest = 0.0f;
    for (const OrbBody& body : m_bodies) largest = std::max(largest, body.radius);

    // Two touching orbs are then never more than one cell apart
    m_cellSize = largest * 2.0f + CLOSE;
    m_origin   = glm::floor(m_bodies.front().position);

    // A power of two, plus one to hold the end of the last bucket
    const std::size_t buckets = std::bit_ceil(static_cast<std::size_t>(count) * 2);
    m_bucketStart.assign(buckets + 1, 0);
    m_bucket.resize(count);
    m_entries.resize(count);

    #pragma omp parallel for schedule(static) if (count >= PARALLEL_FROM * 8)
    for (int i = 0; i < count; ++i)
        m_bucket[i] = bucketOf(cellOf(glm::vec3(m_bodies[i].position - m_origin)));

    // Counting sort. Filling backwards leaves each start pointing at its first entry
    for (const std::uint32_t bucket : m_bucket) ++m_bucketStart[bucket];
    for (std::size_t i = 1; i <= buckets; ++i) m_bucketStart[i] += m_bucketStart[i - 1];
    for (int i = count - 1; i >= 0; --i)
    {
        const glm::vec3 position(m_bodies[i].position - m_origin);
        m_entries[--m_bucketStart[m_bucket[i]]] = { position, m_bodies[i].radius, cellOf(position), i };
    }
}

float OrbPhysics::reachAgainst(const OrbBody& body, const glm::vec3& normal)
{
    if (!body.parts) return body.groundRadius;

    const glm::vec3 direction = -(glm::conjugate(body.orientation) * normal); // In the orb's own axes
    float reach = 0.0f;
    for (const OrbPart& part : *body.parts)
        reach = std::max(reach, glm::dot(part.centre, direction) + glm::length(direction * part.semiAxes));
    return reach * body.groundRadius;
}

void OrbPhysics::findContacts(int index, const GroundQuery& ground, const CollisionWorld& props,
                              const Player& player, std::vector<Contact>& contacts)
{
    OrbBody& body = m_bodies[index];
    const glm::vec3 local(body.position - m_origin);
    const glm::vec3 world(body.position);

    // Terrain or a platform, taken as flat around the point below the orb
    const std::optional<Ground> stand = platform ? platform(world) : std::nullopt;
    const Ground below = stand ? *stand : ground(world.x, world.z);
    const float groundReach = reachAgainst(body, below.normal);
    const float groundDepth = groundReach - (static_cast<float>(body.position.y) - below.height) * below.normal.y;
    if (groundDepth > 0.0f) contacts.push_back({ index, -1, below.normal, groundDepth, groundReach });

    const PlayerGap gap = playerGap(body, player);
    if (gap.depth > -PUSH_REACH) body.restless = true;
    if (gap.depth > 0.0f) contacts.push_back({ index, -1, gap.normal, gap.depth, gap.reach });
    if (isPushed(body, player))
    {
        startle(body, player.feet + glm::dvec3(0.0, player.height, 0.0));
        body.shoved = true;

        // The heavier the orb, the slower the player can walk it along
        constexpr float HEAVINESS = 0.3f;
        const glm::vec3 along = glm::normalize(glm::vec3(gap.normal.x, 0.0f, gap.normal.z));
        Contact push{ index, -1, along, SLOP, gap.reach };
        push.bounce  = glm::dot(player.walking, glm::vec2(along.x, along.z)) / (1.0f + HEAVINESS / body.inverseMass);
        push.pushing = true;
        contacts.push_back(push);
    }

    props.forEachPropContact(world, body.radius, [&](const glm::vec3& normal, float depth, float speed)
    {
        Contact contact{ index, -1, normal, depth, body.radius };
        contact.approach = speed;
        contacts.push_back(contact);
    }, CollisionWorld::Props::Upright);

    // On a boulder its true shape counts, as on the ground, and that may reach further than the sphere
    constexpr float FURTHEST = 1.5f; // Radii
    const float around = std::max(body.radius, FURTHEST * body.groundRadius);
    props.forEachPropContact(world, around, [&](const glm::vec3& normal, float depth, float)
    {
        const float reach = std::min(reachAgainst(body, normal), around);
        depth -= around - reach;
        if (depth <= 0.0f) return;
        Contact contact{ index, -1, normal, depth, reach };
        constexpr float SIDE = 0.5f; // Height of the normal. Rubbing along a side would take the height out of a jump
        contact.slippery = body.holdsAttitude && normal.y < SIDE;
        contacts.push_back(contact);
    }, CollisionWorld::Props::Boulders);

    const glm::ivec2 cell = cellOf(local);
    for (int z = cell.y - 1; z <= cell.y + 1; ++z)
    {
        for (int x = cell.x - 1; x <= cell.x + 1; ++x)
        {
            const glm::ivec2 neighbour(x, z);
            const std::uint32_t bucket = bucketOf(neighbour);
            for (std::uint32_t i = m_bucketStart[bucket]; i < m_bucketStart[bucket + 1]; ++i)
            {
                const Entry& other = m_entries[i];
                if (other.index == index || other.cell != neighbour) continue; // Cells can share a bucket

                const glm::vec3 offset = local - other.position;
                const float reach = body.radius + other.radius;
                const float distanceSquared = glm::dot(offset, offset);
                if (distanceSquared >= (reach + CLOSE) * (reach + CLOSE)) continue;

                const OrbBody& otherBody = m_bodies[other.index];
                const bool otherLooks = !otherBody.asleep;
                if (otherLooks && other.index < index) continue; // It reports this contact itself

                const float distance = std::sqrt(distanceSquared);
                const glm::vec3 normal = distance > 0.0f ? offset / distance : glm::vec3(0.0f, 1.0f, 0.0f);
                contacts.push_back({ index, other.index, normal, reach - distance, body.radius, other.radius });
            }
        }
    }
}

void OrbPhysics::wakeTouched()
{
    for (const Contact& c : m_contacts)
    {
        if (c.b < 0 || !m_bodies[c.b].asleep) continue;

        const OrbBody& mover = m_bodies[c.a];
        // Any quick movement counts, as an orb leaving may be what held the other one up
        if (!mover.disturbed && glm::length(mover.velocity) < WAKE_SPEED) continue;

        OrbBody& sleeper = m_bodies[c.b];
        wake(sleeper);
    }
    for (const int i : m_awake) m_bodies[i].disturbed = false; // The newly woken get their turn next step
}

float OrbPhysics::movableInverseMass(int index) const
{
    if (index < 0) return 0.0f;
    const OrbBody& body = m_bodies[index];
    return body.asleep ? 0.0f : body.inverseMass;
}

float OrbPhysics::movableInverseInertia(int index) const
{
    if (index < 0) return 0.0f;
    const float radius = m_bodies[index].groundRadius;
    return movableInverseMass(index) * 2.5f / (radius * radius); // A solid ball
}

void OrbPhysics::solveVelocities()
{
    std::erase_if(m_contacts, [](const Contact& c) { return c.depth <= 0.0f; });

    const auto relativeVelocity = [&](const Contact& c)
    {
        return c.b < 0 ? m_bodies[c.a].velocity : m_bodies[c.a].velocity - m_bodies[c.b].velocity;
    };

    for (Contact& c : m_contacts)
    {
        if (c.pushing) continue;

        constexpr float BELOW = 0.5f; // Contacts up to 60 degrees off straight down can carry an orb
        OrbBody* lands = nullptr;
        if (c.normal.y > BELOW)                    lands = &m_bodies[c.a];
        else if (c.b >= 0 && c.normal.y < -BELOW) lands = &m_bodies[c.b];
        if (lands) lands->supported = true;

        const float approach = c.approach - glm::dot(relativeVelocity(c), c.normal);
        const bool  bounces  = approach > BOUNCE_SPEED && !(lands && lands->softLanding);
        c.bounce = c.approach + (bounces ? approach * settings.bounciness : 0.0f);

        constexpr float HARD_LANDING = 3.5f;
        if (c.b < 0 && lands && approach > HARD_LANDING) m_landings.push_back({ c.a, approach });

        // The slower one did not see it coming
        constexpr float STARTLING_SPEED = 3.0f;
        if (c.b >= 0 && approach > STARTLING_SPEED)
        {
            OrbBody& a = m_bodies[c.a];
            OrbBody& b = m_bodies[c.b];
            const bool aIsSlower = glm::length(a.velocity) < glm::length(b.velocity);
            startle(aIsSlower ? a : b, (aIsSlower ? b : a).position);
        }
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
            OrbBody& a = m_bodies[c.a];
            OrbBody* b = c.b < 0 ? nullptr : &m_bodies[c.b];
            const float massA = movableInverseMass(c.a),    massB = movableInverseMass(c.b);
            const float turnA = movableInverseInertia(c.a), turnB = movableInverseInertia(c.b);

            // Push apart. Contacts push but never pull
            const float wanted = c.bounce - glm::dot(relativeVelocity(c), c.normal);
            const float strongest = c.pushing ? PUSH_STRENGTH * STEP : std::numeric_limits<float>::max();
            const float total  = glm::clamp(c.impulse + wanted / (massA + massB), 0.0f, strongest);
            const glm::vec3 push = c.normal * (total - c.impulse);
            c.impulse = total;
            a.velocity += push * massA;
            if (b) b->velocity -= push * massB;
            if (c.pushing || c.slippery || (!b && a.strides)) continue; // Hands slip, so that the orb can roll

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

            // Soft ground resists rolling, or orbs would never stop. One that holds its attitude digs in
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

void OrbPhysics::move()
{
    for (const int i : m_awake)
    {
        OrbBody& body = m_bodies[i];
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

void OrbPhysics::updateSleep()
{
    for (const int i : m_awake)
    {
        OrbBody& body = m_bodies[i];
        const bool still = glm::length(body.velocity) < SLEEP_SPEED
                        && glm::length(body.spin + body.turning) * body.groundRadius < SLEEP_SPEED;
        body.stillTime = still ? body.stillTime + STEP : 0.0f;
    }

    // An orb leaning on one that still moves has to wait for it
    for (const Contact& c : m_contacts)
    {
        if (c.b < 0) continue;
        OrbBody &a = m_bodies[c.a], &b = m_bodies[c.b];
        if (!b.asleep && b.stillTime == 0.0f) a.restless = true;
        if (a.stillTime == 0.0f) b.restless = true;
    }

    for (const int i : m_awake)
    {
        OrbBody& body = m_bodies[i];
        if (body.stillTime < SLEEP_DELAY || body.restless || body.holdsAttitude) continue;
        body.asleep   = true;
        body.velocity = body.spin = glm::vec3(0.0f);
        body.previous = body.position;
        body.previousOrientation = body.orientation;
    }
}
