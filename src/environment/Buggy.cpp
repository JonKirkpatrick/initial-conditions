#include "environment/Buggy.h"
#include "environment/Heading.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <string>

namespace {

constexpr const char* CORNERS[4] = { "FL", "FR", "RL", "RR" };

const glm::vec3 UP(0.0f, 1.0f, 0.0f), RIGHT(1.0f, 0.0f, 0.0f), BACK(0.0f, 0.0f, 1.0f);
const glm::vec3 CENTRE(0.0f, 0.42f, 0.0f);   // Of its mass, in the model
const glm::vec3 INERTIA(0.40f, 0.46f, 0.24f); // Per kilogram, about its X, Y and Z axes

constexpr float SQUEEZED = 0.11f, HANGING = -0.12f; // Metres the wheels go up and down
constexpr float HALF_LONG = 0.5f;                   // Metres from its middle to the circles it runs into things with

/// Shortest turn from one direction to another.
glm::quat between(const glm::vec3& from, const glm::vec3& to)
{
    return glm::normalize(glm::quat(1.0f + glm::dot(from, to), glm::cross(from, to)));
}

float share(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }

} // namespace

Buggy::Frame Buggy::Frame::of(const Model& model)
{
    Frame frame{};
    for (const ModelNode& node : model.nodes())
    {
        for (int i = 0; i < 4; ++i)
        {
            const std::string corner = CORNERS[i];
            if (node.name == "Arm" + corner)   frame.arms[i]   = node.origin;
            if (node.name == "Wheel" + corner) frame.wheels[i] = node.origin;
            if (node.name == "Shock" + corner) frame.shocks[i] = node.origin;
            if (node.name == "Rod" + corner)   frame.rods[i]   = node.origin;
            if (i < 2 && node.name == "Steer" + corner) frame.knuckles[i] = node.origin;
        }
        if (node.name == "SteeringWheel") frame.steeringWheel = node.origin;
        if (node.name == "column")        frame.column        = node.origin;
        if (node.name == "seat")          frame.seat          = node.origin;
    }
    return frame;
}

Buggy::Buggy(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world)
    : Vehicle({ .radius = 0.8f, .height = 1.4f, .reach = { 0.95f, 1.35f }, .seat = frame.seat,
                .eyes = { 0.0f, 1.13f, 0.2f }, .lamp = { 0.0f, 0.72f, -1.2f }, .turnsToLook = false, .shovesOrbs = true,
                .grip = { frame.seat + glm::vec3(0.115f, 0.44f, -0.50f), { 0.0f, 0.55f, -0.55f }, "SteeringWheel" } }),
      m_frame(frame)
{
    // Flat on the slope, and then its springs settle
    m_turned = between(UP, world.normal(place.x, place.z)) * Heading::facing(heading);
    m_centre = glm::dvec3(place.x, world.height(place.x, place.z), place.z) + glm::dvec3(m_turned * CENTRE);
    for (int i = 0; i < 240 && !m_isResting; ++i) update({ .stop = true }, world, 1.0f / 60.0f);
}

glm::vec3 Buggy::position() const { return glm::vec3(m_centre - glm::dvec3(m_turned * CENTRE)); }
glm::vec2 Buggy::heading()  const { return Heading::of(m_turned); }
float     Buggy::ahead()    const { return -glm::dot(m_velocity, m_turned * BACK); }
Vehicle::Joint Buggy::body() const { return { position(), m_turned }; }

void Buggy::bump(const glm::vec3& shift, const glm::vec3& change)
{
    m_centre   += glm::dvec3(shift);
    m_velocity += change;
    m_isResting = false;
}

void Buggy::update(const Wish& wish, const World& world, float dt)
{
    constexpr float LONGEST_STEP = 1.0f / 60.0f, LONGEST_FRAME = 0.1f, FINE_STEP = 1.0f / 240.0f;
    dt = std::min(dt, LONGEST_FRAME);

    // Left alone, it stays exactly where it is
    const bool isAsked = !wish.stop && (wish.way.y != 0.0f || glm::length(m_velocity) > 1.0f);
    if (m_isResting && !isAsked)
    {
        steer(wish, dt);
        sound(wish, dt);
        return;
    }
    m_isResting = false;

    const int count = std::max(static_cast<int>(std::ceil(dt / LONGEST_STEP - 0.01f)), 1);
    const float part = dt / static_cast<float>(count);
    for (int i = 0; i < count; ++i)
    {
        steer(wish, part);
        const glm::dvec3 before    = m_centre;
        const glm::vec2  way       = heading();
        const int        fineCount = std::max(static_cast<int>(std::ceil(part / FINE_STEP - 0.01f)), 1);
        for (int j = 0; j < fineCount; ++j) step(wish, world, part / static_cast<float>(fineCount));
        if (world.slide) keepOut(world, before, std::atan2(-way.x, -way.y), part);

        // At rest once it has hardly moved for a moment
        constexpr float SLOW = 0.12f, CALM = 0.12f, WAIT = 0.35f; // Metres, radians per second, seconds
        const bool isDown  = std::ranges::count_if(m_wheels, [](const Wheel& wheel) { return wheel.isDown; }) >= 3;
        const bool isStill = isDown && glm::length(m_velocity) < SLOW && glm::length(m_spin) < CALM;
        m_still = isStill && wish.way.y == 0.0f ? m_still + part : 0.0f;
        if (m_still > WAIT)
        {
            m_isResting = true;
            m_velocity  = m_spin = glm::vec3(0.0f);
            for (Wheel& wheel : m_wheels) wheel.rolling = 0.0f;
        }
    }

    for (Wheel& wheel : m_wheels)
    {
        wheel.shown += (std::clamp(wheel.squeeze, HANGING, SQUEEZED) - wheel.shown) * share(40.0f, dt);
        wheel.turned = std::remainder(wheel.turned + wheel.rolling * dt, glm::two_pi<float>());
    }
    sound(wish, dt);
}

void Buggy::steer(const Wish& wish, float dt)
{
    const float pace  = ahead();
    const float speed = std::abs(pace);
    const float aside = glm::dot(m_velocity, m_turned * RIGHT);
    constexpr float ROLLING = 3.0f; // Metres per second
    m_slip = pace > ROLLING ? std::atan2(aside, pace) : 0.0f;

    // No further than the front tyres can hold. In a slide the wheels turn towards where it goes, as real ones do
    constexpr float HELD = 13.0f, SPARE = 0.05f, SELF_STEERING = 0.75f, QUICK = 3.2f; // Radians per second
    const float base     = m_frame.wheels[2].z - m_frame.wheels[0].z;
    const float furthest = std::min(settings.steering, std::atan(base * HELD / std::max(speed * speed, 1.0f)) + SPARE);
    const float goal     = std::clamp(wish.way.x * furthest + SELF_STEERING * m_slip, -settings.steering, settings.steering);
    m_steering += std::clamp(goal - m_steering, -QUICK * dt, QUICK * dt);
}

void Buggy::step(const Wish& wish, const World& world, float dt)
{
    const glm::mat3 axes = glm::mat3_cast(m_turned);
    const glm::vec3 up   = axes[1];
    const float     pace = ahead();

    // What the driver does with the pedals
    const float seaDepth = std::max(world.seaLevel - position().y, 0.0f);
    float push = 0.0f, brake = 0.0f;
    constexpr float COASTING = 0.7f; // Slowing down by itself, per second
    if (wish.stop) brake = settings.brakes;
    else if (wish.way.y > 0.0f)
    {
        if (pace < -0.5f) brake = settings.brakes;
        else push = settings.push * wish.way.y * std::max(1.0f - std::pow(pace / settings.topSpeed, 3.0f), 0.0f);
    }
    else if (wish.way.y < 0.0f)
    {
        if (pace > 0.5f) brake = settings.brakes;
        else push = 0.7f * settings.push * wish.way.y * std::max(1.0f + pace / settings.backwards, 0.0f);
    }
    else brake = COASTING;
    push *= glm::mix(1.0f, 0.6f, glm::clamp(seaDepth / settings.deepest, 0.0f, 1.0f));

    if (m_getsUp)
    {
        getUp(world, dt);
        return;
    }

    glm::vec3 force(0.0f, -settings.gravity, 0.0f), torque(0.0f);
    int down = 0;
    for (int i = 0; i < 4; ++i)
    {
        Wheel&          wheel  = m_wheels[i];
        const bool      isRear = i >= 2;
        const float     radius = m_frame.wheels[i].y;
        const glm::vec3 arm    = axes * (m_frame.wheels[i] - CENTRE);
        const glm::dvec3 hub   = m_centre + glm::dvec3(arm);
        const float     x = static_cast<float>(hub.x), z = static_cast<float>(hub.z);
        const glm::vec3 normal = world.normal(x, z);
        const float     above  = static_cast<float>(hub.y - world.height(x, z)) * normal.y;
        const float     facing = glm::dot(up, normal);

        // How far the ground pushes the wheel up from where it is on level ground
        constexpr float DEEPEST = 0.3f; // Metres. The springs must not throw it about
        wheel.squeeze = facing > 0.5f ? std::min((radius - above) / facing, DEEPEST) : HANGING;
        wheel.isDown  = wheel.squeeze > HANGING;
        const float radiusTurned = wheel.rolling * radius;
        if (!wheel.isDown)
        {
            wheel.squeeze = HANGING;
            wheel.rolling += (push > 0.0f ? 6.0f : -wheel.rolling) * dt;
            continue;
        }
        ++down;

        const glm::vec3 contact = arm - normal * std::min(above, radius);
        const glm::vec3 moving  = m_velocity + glm::cross(m_spin, contact);

        const float sag  = settings.gravity / (4.0f * settings.stiffness);
        const float stop = std::max(wheel.squeeze - SQUEEZED, 0.0f); // Metres past the end of its spring
        const float load = std::max(settings.stiffness * (wheel.squeeze + sag) + 9.0f * settings.stiffness * stop
                                    - settings.damping * (1.0f + (stop > 0.0f ? 1.5f : 0.0f)) * glm::dot(moving, normal), 0.0f);
        force  += normal * load;
        torque += glm::cross(contact, normal * load);

        // The tyre: along the way it rolls, and to its side
        const float     turn = isRear ? 0.0f : m_steering;
        glm::vec3       along = axes * glm::vec3(std::sin(turn), 0.0f, -std::cos(turn));
        along = glm::normalize(along - normal * glm::dot(along, normal));
        const glm::vec3 side  = glm::cross(along, normal);
        const float     rolls = glm::dot(moving, along), slides = glm::dot(moving, side);

        const float grip   = load * (isRear ? settings.rearGrip : settings.frontGrip);
        const bool  isHeld = isRear && wish.jump;
        constexpr float FIRMNESS = 30.0f, CORNERING = 8.0f, SLOWEST = 2.0f;
        float onward = push * (isRear ? 0.31f : 0.19f) - std::clamp(rolls * FIRMNESS, -brake / 4.0f, brake / 4.0f);
        if (isHeld) onward = -std::clamp(rolls * FIRMNESS, -0.75f * grip, 0.75f * grip);
        const float angle  = CORNERING * slides / std::max(std::abs(rolls), SLOWEST);
        float sideways = -grip * (isHeld ? settings.locked : 1.0f) * angle / std::sqrt(1.0f + angle * angle);

        const float asked = std::hypot(onward, sideways);
        const bool  spins = asked > grip && push != 0.0f && isRear;
        if (asked > grip) { onward *= grip / asked; sideways *= grip / asked; }

        constexpr float LOWER = 1.3f; // Of the real height of its centre, to lean more in bends
        const glm::vec3 pull  = along * onward + side * sideways;
        const glm::vec3 lever = contact + up * glm::dot(contact, up) * (LOWER - 1.0f);
        force  += pull;
        torque += glm::cross(lever, pull);

        const float rolled = isHeld ? 0.0f : rolls + (spins ? std::copysign(4.0f, push) : 0.0f);
        wheel.rolling += (rolled - radiusTurned) / radius * share(25.0f, dt);
    }

    // Its frame must not go into the ground
    static const std::array<glm::vec3, 11> BUMPERS{ {
        { -0.45f, 0.38f, -1.2f }, { 0.45f, 0.38f, -1.2f }, { -0.3f, 0.45f, 1.15f }, { 0.3f, 0.45f, 1.15f },
        { -0.4f, 1.55f, 0.7f }, { 0.4f, 1.55f, 0.7f }, { 0.0f, 0.29f, 0.0f },
        { -0.88f, 0.36f, -0.8f }, { 0.88f, 0.36f, -0.8f }, { -0.88f, 0.4f, 0.78f }, { 0.88f, 0.4f, 0.78f } } };
    bool scrapes = false;
    for (const glm::vec3& point : BUMPERS)
    {
        const glm::vec3  arm   = axes * (point - CENTRE);
        const glm::dvec3 place = m_centre + glm::dvec3(arm);
        const float x = static_cast<float>(place.x), z = static_cast<float>(place.z);
        const glm::vec3 normal = world.normal(x, z);
        const float     depth  = (world.height(x, z) - static_cast<float>(place.y)) * normal.y;
        if (depth <= 0.0f) continue;
        scrapes = true;

        constexpr float HARDNESS = 260.0f, SOFTENING = 9.0f, RUBBING = 0.35f;
        const glm::vec3 moving = m_velocity + glm::cross(m_spin, arm);
        const float     out    = glm::dot(moving, normal);
        const float     load   = std::max(HARDNESS * depth - SOFTENING * out, 0.0f);
        const glm::vec3 slides = moving - normal * out;
        const glm::vec3 push   = normal * load - slides * std::min(RUBBING * load / std::max(glm::length(slides), 0.01f), 10.0f);
        force  += push;
        torque += glm::cross(arm, push);
    }

    force -= m_velocity * (0.02f + 0.005f * glm::length(m_velocity) + 3.0f * seaDepth * seaDepth);
    if (seaDepth > settings.deepest)
    {
        // On into deep water is no way to go
        const glm::vec3 normal = world.normal(static_cast<float>(m_centre.x), static_cast<float>(m_centre.z));
        const glm::vec2 out(-normal.x, -normal.z);
        if (glm::length(out) > 0.001f)
        {
            const glm::vec2 shore  = glm::normalize(out);
            const float     deeper = -glm::dot(glm::vec2(m_velocity.x, m_velocity.z), shore);
            const float     back   = 8.0f * (seaDepth - settings.deepest) + 6.0f * std::max(deeper, 0.0f);
            force += glm::vec3(shore.x, 0.0f, shore.y) * back;
        }
    }

    m_sinceGround = down > 0 || scrapes ? 0.0f : m_sinceGround + dt;

    glm::vec3 turning = axes * ((glm::transpose(axes) * torque) / INERTIA);
    const glm::vec3 tumbling = m_spin - UP * m_spin.y;
    if (down == 0 && !scrapes)
    {
        // Comes down on its wheels more often than not
        turning += glm::cross(up, UP) * 9.0f - tumbling * 1.6f;
    }

    // Fell over: it gets up again after a moment
    constexpr float TOPPLED = 0.5f, SLOWED = 3.0f, MOMENT = 0.5f; // Height of its up direction, metres per second, seconds
    m_fallen = up.y < TOPPLED && scrapes && glm::length(m_velocity) < SLOWED ? m_fallen + dt : std::max(m_fallen - dt, 0.0f);
    m_getsUp = m_fallen > MOMENT;

    m_velocity += force * dt;
    m_spin     += turning * dt;
    m_spin     *= std::exp(-0.4f * dt);
    if (down >= 2) m_spin -= up * glm::dot(m_spin, up) * share(1.2f, dt);

    constexpr float FASTEST_SPIN = 9.0f;
    if (glm::length(m_spin) > FASTEST_SPIN) m_spin = glm::normalize(m_spin) * FASTEST_SPIN;

    m_centre += glm::dvec3(m_velocity) * static_cast<double>(dt);
    const float angle = glm::length(m_spin) * dt;
    if (angle > 1.0e-7f) m_turned = glm::normalize(glm::angleAxis(angle, glm::normalize(m_spin)) * m_turned);
}

void Buggy::getUp(const World& world, float dt)
{
    // Lifts itself clear of the ground, and rolls about its length. On its back either side will do
    const glm::mat3 axes = glm::mat3_cast(m_turned);
    const glm::vec3 up   = axes[1];
    glm::vec3 axis = glm::cross(up, UP);
    axis = glm::length(axis) > 0.15f ? glm::normalize(axis) : axes[2];

    constexpr float CLEAR = 1.0f, PACE = 3.5f, FIRMNESS = 40.0f, CALM = 9.0f; // Metres, radians per second
    const float ground = world.height(static_cast<float>(m_centre.x), static_cast<float>(m_centre.z));
    const float lift   = FIRMNESS * (ground + CLEAR - static_cast<float>(m_centre.y)) - CALM * m_velocity.y;
    m_velocity   *= glm::vec3(std::exp(-3.0f * dt), 1.0f, std::exp(-3.0f * dt));
    m_velocity.y += lift * dt;
    m_spin       += (axis * PACE - m_spin) * share(10.0f, dt);
    m_centre     += glm::dvec3(m_velocity) * static_cast<double>(dt);
    m_turned      = glm::normalize(glm::angleAxis(glm::length(m_spin) * dt, glm::normalize(m_spin)) * m_turned);
    m_sinceGround = 0.0f;
    for (Wheel& wheel : m_wheels) wheel.isDown = false;

    constexpr float UPRIGHT = 0.93f;
    if (up.y > UPRIGHT)
    {
        m_getsUp = false;
        m_fallen = 0.0f;
        m_spin  *= 0.2f;
    }
}

void Buggy::keepOut(const World& world, const glm::dvec3& before, float yawBefore, float dt)
{
    // Two circles, one behind the other. Whatever stops one of them also turns the buggy
    glm::dvec3 from = before;
    glm::vec2  fromWay(-std::sin(yawBefore), -std::cos(yawBefore));
    std::array<bool, 2> hasHit{};
    constexpr int PASSES = 3;
    for (int pass = 0; pass < PASSES; ++pass)
    {
        const glm::vec2 way = heading();
        std::array<glm::vec2, 2> moved{};
        for (int i = 0; i < 2; ++i)
        {
            const float     end = i == 0 ? HALF_LONG : -HALF_LONG;
            const glm::vec2 start = Heading::flat(from) + fromWay * end, goal = Heading::flat(m_centre) + way * end;
            glm::vec3       ignored(m_velocity);
            moved[i] = world.slide(start, goal, dt, ignored) - goal;
            const float distance = glm::length(moved[i]);
            if (distance < 0.003f) { moved[i] = glm::vec2(0.0f); continue; }
            if (hasHit[i]) continue;
            hasHit[i] = true;

            constexpr float BOUNCE = 0.25f;
            const glm::vec2 out   = moved[i] / distance, arm = way * end;
            const float     lever = arm.y * out.x - arm.x * out.y; // About the Y axis
            const float     into  = glm::dot(Heading::flat(m_velocity), out) + m_spin.y * lever;
            if (into >= 0.0f) continue;
            const float blow = -(1.0f + BOUNCE) * into / (1.0f + lever * lever / INERTIA.y);
            m_velocity.x += out.x * blow;
            m_velocity.z += out.y * blow;
            m_spin.y     += lever * blow / INERTIA.y;
        }
        if (moved[0] == glm::vec2(0.0f) && moved[1] == glm::vec2(0.0f)) break;

        const glm::vec2 shift = (moved[0] + moved[1]) * 0.5f, twist = (moved[0] - moved[1]) * 0.5f;
        m_centre.x += shift.x;
        m_centre.z += shift.y;
        const float yaw = std::clamp((way.y * twist.x - way.x * twist.y) / HALF_LONG, -0.2f, 0.2f);
        m_turned = glm::normalize(glm::angleAxis(yaw, UP) * m_turned);
        from     = m_centre;
        fromWay  = heading();
    }
}

void Buggy::sound(const Wish& wish, float dt)
{
    // Three gears, each up to its own speed
    constexpr float GEARS[] = { 5.5f, 11.5f, 21.0f };
    const float speed = std::abs(ahead());
    int gear = 0;
    while (gear < 2 && speed > GEARS[gear]) ++gear;
    const float low  = gear == 0 ? 0.0f : 0.45f;
    const float revs = low + (1.0f - low) * std::min((speed - (gear == 0 ? 0.0f : GEARS[gear - 1]))
                                                     / (GEARS[gear] - (gear == 0 ? 0.0f : GEARS[gear - 1])), 1.0f);
    const bool  isPushed = !wish.stop && wish.way.y != 0.0f;
    const float pitch    = 0.75f + 1.35f * revs + (isPushed ? 0.12f : 0.0f) + (isInAir() && isPushed ? 0.4f : 0.0f);
    m_voice.pitch  += (pitch - m_voice.pitch) * share(9.0f, dt);
    m_voice.volume += ((isPushed ? 0.9f : 0.5f) - m_voice.volume) * share(6.0f, dt);
}

Vehicle::PlacedPart Buggy::part(std::string_view name) const
{
    const Joint origin = body();
    const auto  at     = [](const Joint& joint, const glm::vec3& offset) { return joint.position + joint.rotation * offset; };

    if (name == "SteeringWheel")
    {
        constexpr float GEARING = 3.2f;
        const glm::vec3 axle = glm::normalize(m_frame.column - m_frame.steeringWheel);
        return { m_frame.steeringWheel, { onBody(m_frame.steeringWheel), origin.rotation * glm::angleAxis(-m_steering * GEARING, axle) } };
    }
    for (int i = 0; i < 4; ++i)
    {
        if (!name.ends_with(CORNERS[i])) continue;
        name.remove_suffix(2);
        const Wheel& wheel   = m_wheels[i];
        const bool   isFront = i < 2;

        // The front arms swing about an axle that points ahead, and the rear ones about one that points sideways
        const glm::vec3 hub  = isFront ? m_frame.knuckles[i] : m_frame.wheels[i];
        const glm::vec3 beam = hub - m_frame.arms[i];
        const glm::quat swung = isFront ? glm::angleAxis(std::asin(std::clamp(wheel.shown / beam.x, -0.9f, 0.9f)), BACK)
                                        : glm::angleAxis(-std::asin(std::clamp(wheel.shown / beam.z, -0.9f, 0.9f)), RIGHT);
        const Joint arm{ onBody(m_frame.arms[i]), origin.rotation * swung };
        if (name == "Arm") return { m_frame.arms[i], arm };

        const glm::quat rolled = glm::angleAxis(-wheel.turned, RIGHT);
        const Joint     knuckle{ at(arm, beam), isFront ? origin.rotation * glm::angleAxis(-m_steering, UP) : arm.rotation };
        if (name == "Steer") return { hub, knuckle };
        if (name == "Wheel") return { m_frame.wheels[i], { at(knuckle, m_frame.wheels[i] - hub), knuckle.rotation * rolled } };

        // The spring points at its rod, wherever the arm takes that
        const glm::vec3 low    = at(arm, m_frame.rods[i] - m_frame.arms[i]), top = onBody(m_frame.shocks[i]);
        const glm::quat aiming = between(origin.rotation * glm::normalize(m_frame.rods[i] - m_frame.shocks[i]), glm::normalize(low - top)) * origin.rotation;
        if (name == "Shock") return { m_frame.shocks[i], { top, aiming } };
        if (name == "Rod")   return { m_frame.rods[i], { low, aiming } };
        break;
    }
    return { glm::vec3(0.0f), origin };
}
