/**
 * @file Campfire.h
 * @brief How a campfire flickers, burns and throws sparks.
 */

#pragma once

#include "environment/SmallLights.h"

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

/** @brief What campfires are like. Read from campfire.json. Lengths are in metres. */
struct CampfireKind
{
    struct Light
    {
        glm::vec3 colour{ 1.0f, 0.50f, 0.18f };
        float     brightness = 2.0f;
        float     reach      = 24.0f;
        float     core       = 2.5f; ///< Where half of it is left.
        float     height     = 0.7f; ///< Above the ground.
        float     flicker    = 0.2f; ///< Share of the brightness that comes and goes.
    } light;

    struct Flames
    {
        int   count   = 28;
        float height  = 1.0f;
        float width   = 0.16f; ///< Of one tongue, from its middle to its side.
        float spread  = 0.26f; ///< From the middle of the fire to the outermost ones.
        float seconds = 0.8f;  ///< That each one lasts.
        float leans   = 0.06f; ///< Metres to the side, for every metre per second of wind.
    } flames;

    struct Embers
    {
        int   count   = 14;
        float size    = 0.011f;
        float rise    = 1.2f; ///< Metres per second.
        float seconds = 2.4f;
    } embers;

    float crackle = 0.6f; ///< How loud it is close by, 0 to 1.
};

/** @brief Reads the file. What it leaves out stays as above, and what is wrong is reported and left out. */
CampfireKind loadCampfireKind(const std::string& path);

/**
 * @brief One fire. What it looks like only depends on the time and the wind, so there is nothing to keep up to date.
 */
class Campfire
{
public:
    /** @param seed Fires with different ones do not flicker in step. */
    Campfire(const glm::vec3& ground, float scale, std::uint32_t seed) : m_ground(ground), m_scale(scale), m_seed(seed) {}

    /** @brief Around 1. It never jumps. */
    float flicker(const CampfireKind& kind, double time) const;

    PointLight light(const CampfireKind& kind, double time) const;

    /**
     * @brief Adds its flames, its embers and the glow of its bed.
     * @param wind Metres per second along X and Z.
     */
    void glow(const CampfireKind& kind, double time, const glm::vec2& wind, std::vector<Glow>& glows) const;

    const glm::vec3& ground() const { return m_ground; }

private:
    float chance(std::uint32_t which, std::int64_t round, std::uint32_t use) const;

    glm::vec3     m_ground;
    float         m_scale;
    std::uint32_t m_seed;
};
