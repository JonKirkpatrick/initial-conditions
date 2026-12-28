/**
 * @file Weather.h
 * @brief Wind and clouds that change by themselves.
 */

#pragma once

#include <array>
#include <glm/glm.hpp>
#include <random>

/**
 * @brief Holds one kind of weather for some minutes, then lets it turn slowly into the next.
 *
 * Kinds follow each other step by step, so that a gale is never far from grey skies.
 */
class Weather
{
public:
    /** @brief What the rest of the scene sees of it. */
    struct Now
    {
        glm::vec2 windDirection{ 1.0f, 0.0f }; ///< Way the wind blows, as X and Z of length 1.
        float     windSpeed  = 2.0f;           ///< Metres per second.
        float     cloudCover = 0.4f;           ///< Share of the sky.

        bool operator==(const Now&) const = default;
    };

    struct Kind
    {
        const char* name;
        glm::vec2   wind;   ///< Lowest and highest speed.
        glm::vec2   clouds; ///< Lowest and highest cover.
    };

    static constexpr std::array<Kind, 6> KINDS{ {
        { "Calm and clear", { 0.5f, 2.0f }, { 0.05f, 0.25f } },
        { "Fair",           { 2.0f, 4.0f }, { 0.30f, 0.50f } },
        { "Fresh",          { 4.0f, 6.0f }, { 0.35f, 0.60f } },
        { "Cloudy",         { 3.0f, 5.5f }, { 0.60f, 0.80f } },
        { "Overcast",       { 5.0f, 7.5f }, { 0.85f, 1.00f } },
        { "Gale",           { 8.5f, 10.0f }, { 0.75f, 1.00f } },
    } };

    /** @param seed The same one gives the same weather again. */
    explicit Weather(unsigned int seed);

    /**
     * @brief Moves on.
     * @param now The weather, changed in place. If anything else has changed it since the last
     *            call, it stays that way for a while.
     */
    void update(float dt, Now& now);

    /** @brief Starts to turn into a kind of weather, over this many seconds. */
    void headFor(int kind, float seconds);

    /** @brief The kind that it is, or is turning into. */
    int kind() const { return m_kind; }

    /** @brief Seconds until it has turned, or until it next starts to. */
    float remaining() const { return (m_length - m_age) / pace; }

    bool isTurning() const { return m_isTurning; }

    bool  changesByItself = true;
    float pace = 1.0f; ///< Of the changes. 1 is a few minutes for each.

private:
    void hold();

    std::mt19937 m_rng;
    Now   m_from, m_to, m_last;
    int   m_kind      = 1;
    bool  m_isTurning = false;
    bool  m_hasBegun  = false;
    float m_age       = 0.0f; ///< Seconds that it has held, or turned.
    float m_length    = 0.0f; ///< Seconds that it holds, or turns.
};
