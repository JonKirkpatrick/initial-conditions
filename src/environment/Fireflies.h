/**
 * @file Fireflies.h
 * @brief Where fireflies live, how they drift, and when they blink.
 */

#pragma once

#include "environment/Cover.h"
#include "environment/SmallLights.h"

#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <random>
#include <string>
#include <vector>

/** @brief What fireflies are like. Read from fireflies.json. Lengths are in metres, times in seconds. */
struct FirefliesKind
{
    int       most  = 500;   ///< Around the player, where every place suits them.
    float     range = 45.0f; ///< From the player to the furthest.
    float     size  = 0.16f; ///< Of the glow around one.
    glm::vec3 colour{ 0.80f, 1.0f, 0.25f };
    float     brightness = 1.6f;
    float     flash = 1.0f;          ///< How long each blink lasts.
    glm::vec2 pause{ 1.5f, 5.0f };   ///< Shortest and longest between two.
    glm::vec2 height{ 0.3f, 2.2f };  ///< Lowest and highest above the ground.
    float     drifts = 1.4f;         ///< How far they get from their place.
    glm::vec2 wind{ 4.0f, 8.0f };    ///< Metres per second at which the first and the last hide.
    std::array<float, static_cast<std::size_t>(Cover::Count)> places{}; ///< Share of them on each kind of cover.
};

/** @brief Reads the file. What it leaves out stays as above, and what is wrong is reported and left out. */
FirefliesKind loadFirefliesKind(const std::string& path);

/**
 * @brief Keeps a swarm around the player.
 *
 * Each has a place of its own. One that is left behind gets a new place ahead, so they are as dense everywhere as the land
 * allows. They come out as it gets dark, a few at first, and stay down in strong wind.
 */
class Fireflies
{
public:
    /** @brief What they need to know about the land. */
    struct Ground
    {
        std::function<float(float x, float z)>                heightAt; ///< Of the ground or the water on it.
        std::function<std::optional<float>(float x, float z)> suits;    ///< Share of them that live there, or nothing if that is not known yet.
    };

    explicit Fireflies(const FirefliesKind& kind, unsigned int seed = 5);

    /**
     * @param player World X and Z.
     * @param daylight 0 at night, 1 in full daylight.
     */
    void update(float dt, const glm::vec2& player, float daylight, float windSpeed, const Ground& ground);

    /** @brief Adds those that shine at the moment. */
    void glow(std::vector<Glow>& glows) const { glows.insert(glows.end(), m_glows.begin(), m_glows.end()); }

    const FirefliesKind& kind() const { return m_kind; }

    int shining() const { return static_cast<int>(m_glows.size()); }

    /** @brief How many live around the player, whether they shine or not. */
    int living() const;

    /** @brief Share of them that is out, from 0 by day or in a gale to 1. */
    static float share(const FirefliesKind& kind, float daylight, float windSpeed);

private:
    struct Firefly
    {
        glm::vec2 home;            ///< World X and Z.
        float     luck;            ///< 0 to 1. It lives where more than this share does.
        float     shy;             ///< 0 to 1. The later it comes out.
        float     height, pause, phase;
        std::optional<bool> lives; ///< Nothing until its land is known.
    };

    FirefliesKind        m_kind;
    std::vector<Firefly> m_flies;
    std::vector<Glow>    m_glows;
    std::mt19937         m_rng;
    double               m_time = 0.0;
};
