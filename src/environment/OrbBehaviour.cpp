#include "environment/OrbBehaviour.h"
#include "ecs/ComponentTypes.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

constexpr float MAX_TILT      = glm::radians(10.0f); // Orbs do not mind leaning less than this
constexpr float UPRIGHT       = glm::radians(2.0f);
constexpr float HOP_TILT      = glm::radians(35.0f); // Past this, turning needs a hop
constexpr float TUMBLE_SPEED  = 1.5f;                // Metres per second at the surface; too fast to keep balance
constexpr float SETTLED_TIME  = 0.2f;                // Seconds

/// The shortest turn from an orientation to one with the same heading but upright.
glm::quat upright(const glm::quat& orientation)
{
    const glm::vec3 up = orientation * glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 axis = glm::cross(up, glm::vec3(0.0f, 1.0f, 0.0f));
    if (glm::length(axis) < 0.01f) axis = orientation * glm::vec3(1.0f, 0.0f, 0.0f); // Upside down: somersault
    const float tilt = std::acos(glm::clamp(up.y, -1.0f, 1.0f));
    return glm::normalize(glm::angleAxis(tilt, glm::normalize(axis)) * orientation);
}

} // namespace

void OrbBehaviour::update(OrbPhysics& physics, int index, COrb& orb, float dt)
{
    if (physics.bodies()[index].carried) return;
    rightItself(physics, index, orb, dt);
}

void OrbBehaviour::rightItself(OrbPhysics& physics, int index, COrb& orb, float dt)
{
    const OrbBody& body = physics.bodies()[index];
    const float upwards = (body.orientation * glm::vec3(0.0f, 1.0f, 0.0f)).y;

    if (body.holdsAttitude)
    {
        const bool tumbling = glm::length(body.spin) * body.groundRadius > TUMBLE_SPEED;
        const bool finished = upwards > std::cos(UPRIGHT) && body.stillTime > SETTLED_TIME;
        if (tumbling || finished) physics.releaseAttitude(index);
        return;
    }

    if (upwards > std::cos(MAX_TILT) || (!body.asleep && body.stillTime < SETTLED_TIME))
    {
        orb.getUpDelay = -1.0f;
        return;
    }

    // Lie there for a moment first, each for a different time
    if (orb.getUpDelay < 0.0f) orb.getUpDelay = std::uniform_real_distribution<float>(0.4f, 1.8f)(m_rng);
    orb.getUpDelay -= dt;
    if (orb.getUpDelay > 0.0f) return;

    orb.getUpDelay = -1.0f;
    physics.holdAttitude(index, upright(body.orientation));
    if (upwards < std::cos(HOP_TILT))
    {
        const float height = 0.15f + 0.25f * body.groundRadius;
        physics.pushOff(index, { 0.0f, std::sqrt(2.0f * physics.settings.gravity * height), 0.0f });
    }
}
