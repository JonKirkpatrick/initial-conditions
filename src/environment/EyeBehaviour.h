/**
 * @file EyeBehaviour.h
 * @brief Moves the eyes of animals and characters. They blink, look at things, and show moods.
 */

#pragma once
#include <array>
#include <limits>
#include <random>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

struct CEyes;
enum class EyeMood;

/**
 * @brief What a mood does to the eyes.
 */
struct EyeExpression
{
    const char* name;
    float upperLid; ///< 0 = relaxed, 1 = shut. Negative opens wider, and -0.25 bares the whole top of the eye.
    float lowerLid; ///< 0 = out of sight, 1 = up to the middle of the eye.
    float slant;    ///< Tilt of the upper lids in degrees. Positive lowers them towards the nose, like a frown.
    float pupils;   ///< 0 = as the light has them, 1 = as wide as they go, -1 = as small as they go.
    float blinking; ///< How often it blinks, compared with calm eyes.
};

class EyeBehaviour
{
public:
    /// Every expression, by EyeMood. Can be changed while running.
    std::array<EyeExpression, 8> expressions;

    EyeBehaviour();

    /// Keeps looking at a point in the world, as closely as the eyes can turn, until lookAhead().
    static void lookAt(CEyes& eyes, const glm::vec3& point);
    static void lookAhead(CEyes& eyes);

    /// Shows a mood, and then goes back to calm.
    static void setMood(CEyes& eyes, EyeMood mood, float seconds = std::numeric_limits<float>::infinity());

    /**
     * @param position Between the eyes, in the world.
     * @param orientation Of the character: forward is -Z and up is +Y.
     * @param daylight 0 at night, 1 in full daylight.
     */
    void update(CEyes& eyes, const glm::vec3& position, const glm::quat& orientation, float daylight, float dt);

private:
    float blink(CEyes& eyes, float often, float dt);
    float random(float low, float high);

    std::mt19937 m_rng{ 77 };
};
