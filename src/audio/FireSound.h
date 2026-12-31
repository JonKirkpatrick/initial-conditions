/**
 * @file FireSound.h
 * @brief The crackling of the nearest campfire.
 */

#pragma once

#include <SFML/Audio.hpp>
#include <glm/glm.hpp>
#include <memory>

/** @brief Plays one loop, as loud as the nearest fire is close, and from its direction. */
class FireSound
{
public:
    FireSound();

    FireSound(const FireSound&) = delete;
    FireSound& operator=(const FireSound&) = delete;

    /**
     * @param towards World X, Y and Z from the ears to the fire.
     * @param facing World X and Z the listener looks in.
     * @param loudness Close by, 0 to 1. With 0 it falls silent.
     */
    void update(float dt, const glm::vec3& towards, const glm::vec2& facing, float loudness);

    /** @brief Falls silent until the next update. */
    void pause();

    /** @brief Share of the loudness that is left after some metres. */
    static float carried(float metres);

    float gain() const { return m_gain; }

private:
    std::unique_ptr<sf::Sound> m_loop;
    float m_gain = 0.0f; ///< 0 to 1, follows what it should be.
};
