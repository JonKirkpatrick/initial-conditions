/**
 * @file SmallLights.h
 * @brief What campfires and fireflies hand on to be drawn: lights, what stands in front of them, and glowing specks.
 */

#pragma once

#include <glm/glm.hpp>

/** @brief A light that shines to all sides, such as a campfire. */
struct PointLight
{
    glm::vec3 place{ 0.0f };
    float     reach = 0.0f;   ///< Metres after which nothing is left of it.
    glm::vec3 colour{ 0.0f }; ///< Times its brightness.
    float     core  = 1.0f;   ///< Metres at which half of it is left.
};

/** @brief Something round that throws a soft shadow in the light of a fire. */
struct LightBlocker
{
    glm::vec3 centre{ 0.0f };
    float     radius = 0.0f;
};

/** @brief A small thing that shines by itself: a tongue of a flame, a spark or a firefly. */
struct Glow
{
    glm::vec3 place{ 0.0f };
    float     size  = 0.0f;   ///< Metres from its middle to its side.
    glm::vec3 along{ 0.0f };  ///< From its middle to its tip. Only for flames.
    float     burnt = -1.0f;  ///< How far a flame has burnt out, 0 to 1. Below 0 it is a round speck.
    glm::vec3 colour{ 0.0f }; ///< Times its brightness.
    float     cover = 0.0f;   ///< How much it hides of what is behind it, 0 to 1. Below 0, a speck is only a haze, without a bright middle.
};
static_assert(sizeof(Glow) == 48, "Glow must be three vec4");
