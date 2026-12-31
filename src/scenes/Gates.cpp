#include "scenes/Gates.h"
#include "environment/BallPhysics.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <utility>

void Gates::hang(std::vector<PlacedProps::Hung> hung)
{
    for (PlacedProps::Hung& gate : hung)
        m_gates.push_back({
            .group     = gate.group,
            .index     = gate.index,
            .shapes    = std::move(gate.shapes),
            .hinge     = gate.hinge,
            .length    = gate.length,
            .closedYaw = gate.closedYaw,
            .angle     = gate.swing,
            .target    = gate.swing });
}

bool Gates::useGate(const glm::vec3& from, glm::vec2 ahead, float reach)
{
    constexpr float IN_VIEW = 0.6f; // Cosine of the angle from straight ahead
    constexpr float OPEN    = 90.0f;

    const glm::vec2 position(from.x, from.z);

    Gate* nearest = nullptr;
    float nearestDistance = reach;
    for (Gate& gate : m_gates)
    {
        if (std::abs(from.y - gate.hinge.y) > reach) continue;

        const glm::vec2 direction = PlacedProps::directionOf(gate.closedYaw - gate.angle);
        constexpr int SAMPLES = 16;
        for (int i = 0; i <= SAMPLES; ++i)
        {
            const float     along    = gate.length * static_cast<float>(i) / SAMPLES;
            const glm::vec2 offset   = glm::vec2(gate.hinge.x, gate.hinge.z) + direction * along - position;
            const float     distance = glm::length(offset);
            if (distance >= nearestDistance || glm::dot(offset, ahead) < distance * IN_VIEW) continue;
            nearest = &gate;
            nearestDistance = distance;
        }
    }
    if (nearest == nullptr) return false;

    if (nearest->target != 0.0f) nearest->target = 0.0f;
    else if (std::abs(nearest->angle) > 1.0f)
    {
        // It had not quite closed, so back the way it came
        nearest->target = std::copysign(OPEN, nearest->angle);
    }
    else
    {
        // Away from the player
        const glm::vec2 back = PlacedProps::directionOf(nearest->closedYaw - 90.0f);
        const bool behind = glm::dot(position - glm::vec2(nearest->hinge.x, nearest->hinge.z), back) > 0.0f;
        nearest->target = behind ? -OPEN : OPEN;
    }
    return true;
}

void Gates::turnGate(Gate& gate, float angle, float turning)
{
    PlacedProps::PropGroup& group = m_props.groups()[gate.group];
    const float yaw  = gate.closedYaw - angle;

    ModelInstance& instance = group.placed[gate.index];
    instance = ModelInstance::make(gate.hinge, glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f)),
                                   instance.positionAndScale.w, instance.stretchAndRise.x,
                                   m_props.gateTilt(*group.model, gate.hinge, yaw));
    for (std::size_t i = 0; i < gate.shapes.size(); ++i)
        m_collision.moveProp(gate.shapes[i], group.model->colliders()[i], instance, -glm::radians(turning));
    gate.angle = angle;
}

void Gates::updateGates(float dt, const std::optional<Passer>& player)
{
    constexpr float FAR_END_SPEED = 2.5f;        // Metres per second
    constexpr float SPEED_UP_TIME = 0.4f;        // Seconds. It slows down again just as quickly
    constexpr float LONGEST_STEP  = 1.0f / 30.0f; // A slow frame must not swing a gate past a character
    dt = std::min(dt, LONGEST_STEP);

    for (Gate& gate : m_gates)
    {
        if (gate.angle == gate.target) continue;

        const float fastest      = glm::degrees(FAR_END_SPEED / gate.length);
        const float acceleration = fastest / SPEED_UP_TIME;
        const float left         = std::abs(gate.target - gate.angle);
        gate.speed = std::min({ gate.speed + acceleration * dt, fastest,
                                std::sqrt(2.0f * acceleration * left) + acceleration * dt });

        const float before  = gate.angle;
        const float step    = std::min(gate.speed * dt, left);
        const float turning = std::copysign(gate.speed, gate.target - gate.angle);
        const bool  arrives = step == left;

        // Whoever rests against it or is in its way has to notice
        m_ballPhysics.disturb(gate.hinge, gate.length);

        const auto playerOverlap = [&]
        {
            float most = 0.0f;
            if (!player) return most;
            for (const std::uint32_t shape : gate.shapes)
                most = std::max(most, m_collision.overlap(shape, player->position, player->body));
            return most;
        };
        const auto ballOverlap = [&](const BallBody& ball)
        {
            float most = 0.0f;
            for (const std::uint32_t shape : gate.shapes)
                most = std::max(most, m_collision.overlap(shape, glm::vec3(ball.position), ball.radius));
            return most;
        };

        // Only what it runs into counts, not what already overlaps and is on its way out
        std::vector<std::pair<const BallBody*, float>> balls;
        for (const BallBody& ball : m_ballPhysics.bodies())
        {
            if (glm::distance(ball.position, glm::dvec3(gate.hinge)) < gate.length + ball.radius)
                balls.emplace_back(&ball, ballOverlap(ball));
        }
        const float playerBefore = playerOverlap();
        turnGate(gate, arrives ? gate.target : before + std::copysign(step, turning), arrives ? 0.0f : turning);

        constexpr float TOUCHING = 0.002f; // As in CollisionWorld, or it would nudge the player along
        constexpr float JAMMED   = 0.12f; // More than a character that is free to move ever overlaps
        const float now = playerOverlap();
        const bool blocked = (now > TOUCHING && now > playerBefore)
            || std::any_of(balls.begin(), balls.end(), [&](const auto& ball)
            {
                const float overlap = ballOverlap(*ball.first);
                return overlap > JAMMED && overlap > ball.second;
            });
        if (blocked)
        {
            turnGate(gate, before, 0.0f);
            gate.speed = 0.0f;
        }
        else if (arrives) gate.speed = 0.0f;

        const PlacedProps::PropGroup& group = m_props.groups()[gate.group];
        group.batch->setInstances(group.placed);
    }
}
