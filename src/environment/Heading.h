/**
 * @file Heading.h
 * @brief Directions over the ground, as world X and Z.
 */

#pragma once
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Heading {

inline glm::vec2 flat(const glm::vec3& v)  { return { v.x, v.z }; }
inline glm::vec2 flat(const glm::dvec3& v) { return { static_cast<float>(v.x), static_cast<float>(v.z) }; }

/// Turned clockwise from above, in radians.
inline glm::vec2 rotated(glm::vec2 v, float angle)
{
    const float c = std::cos(angle), s = std::sin(angle);
    return { c * v.x - s * v.y, s * v.x + c * v.y };
}

/// Clockwise angle from one direction to another, from -pi to pi.
inline float angleTo(glm::vec2 from, glm::vec2 to)
{
    return std::atan2(from.x * to.y - from.y * to.x, glm::dot(from, to));
}

/// Upright and looking in a direction.
inline glm::quat facing(glm::vec2 direction)
{
    return glm::angleAxis(std::atan2(-direction.x, -direction.y), glm::vec3(0.0f, 1.0f, 0.0f));
}

/// The direction something looks in, or north if that is straight up or down.
inline glm::vec2 of(const glm::quat& orientation)
{
    const glm::vec2 forward = flat(orientation * glm::vec3(0.0f, 0.0f, -1.0f));
    const float length = glm::length(forward);
    return length > 0.01f ? forward / length : glm::vec2(0.0f, -1.0f);
}

} // namespace Heading
