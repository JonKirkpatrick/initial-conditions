/**
 * @file Limbs.h
 * @brief Turns and bends the limbs of animals. North is -Z, and a limb bends in the plane of up and north.
 */

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

namespace Limbs {

inline const glm::vec3 UP(0.0f, 1.0f, 0.0f), RIGHT(1.0f, 0.0f, 0.0f), AHEAD(0.0f, 0.0f, -1.0f);

inline glm::quat turned(float yaw)   { return glm::angleAxis(yaw, UP); }
inline glm::quat noseUp(float angle) { return glm::angleAxis(angle, RIGHT); }

/// Share of the way to a goal that is covered in a time.
inline float share(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }

inline float wrapped(float angle) { return std::remainder(angle, glm::two_pi<float>()); }

/// Moves an angle or a number towards another, no faster than allowed.
inline float stepTowards(float from, float to, float most) { return from + std::clamp(to - from, -most, most); }

/// Goes up and down once in every hop, and is highest at a share of it.
inline float wave(float phase, float at) { return std::cos(glm::two_pi<float>() * (phase - at)); }

inline float yawOf(glm::vec2 direction) { return std::atan2(-direction.x, -direction.y); }

/// Turn of a bone that points in one direction at rest, seen from the side, to point in another.
inline glm::quat aimed(const glm::vec3& rest, const glm::vec3& now)
{
    const float  swing = std::atan2(now.y, -now.z) - std::atan2(rest.y, -rest.z);
    const float  length = std::max(glm::length(now), 1.0e-4f);
    const glm::vec3 to = now / length, flat = glm::normalize(glm::vec3(0.0f, now.y, now.z) + AHEAD * 1.0e-5f);
    return glm::normalize(glm::quat(1.0f + glm::dot(flat, to), glm::cross(flat, to))) * noseUp(swing);
}

/// Where the joint between two bones goes, and the end of the second one. It sticks out to the front, or to the back.
inline std::array<glm::vec3, 2> bent(float upper, float lower, const glm::vec3& from, const glm::vec3& to, bool forwards)
{
    glm::vec3   along = to - from;
    const float wide  = std::max(glm::length(along), 1.0e-4f);
    along /= wide;
    const float length = std::clamp(wide, std::abs(upper - lower) + 1.0e-3f, (upper + lower) * 0.999f);
    const float before = (upper * upper - lower * lower + length * length) / (2.0f * length);
    const float aside  = std::sqrt(std::max(upper * upper - before * before, 0.0f));
    glm::vec3 out = AHEAD - along * glm::dot(AHEAD, along);
    out = glm::length(out) > 1.0e-4f ? glm::normalize(out) : UP;
    return { from + along * before + out * (forwards ? aside : -aside), from + along * length };
}

/// Without its part to the side.
inline glm::vec3 flat(const glm::vec3& bone) { return { 0.0f, bone.y, bone.z }; }

} // namespace Limbs
