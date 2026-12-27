#include "environment/EyeBehaviour.h"
#include "ecs/ComponentTypes.hpp"

#include <algorithm>
#include <cmath>

namespace {

// Pupil dilation, as sent to the shaders
constexpr float PUPILS_SMALLEST = 0.25f;
constexpr float PUPILS_DAY      = 0.5f;
constexpr float PUPILS_NIGHT    = 1.4f;
constexpr float PUPILS_WIDEST   = 2.0f;

constexpr float SHUT = 1.05f; // Eyelid closure that leaves no gap at all

/// Moves a value towards another, quickly at first. The rate is per second.
template<typename T>
void approach(T& value, const T& target, float rate, float dt)
{
    value += (target - value) * (1.0f - std::exp(-rate * dt));
}

/// Gaze towards a direction in the character's own axes. A length of 1 is as far as the eyes turn.
glm::vec2 gazeTowards(const glm::vec3& direction)
{
    constexpr float FURTHEST = 0.57735027f; // Tangent of 30 degrees. Must match maxGazeSpread in the orb shaders
    const glm::vec2 sideways(direction.x, direction.y);
    const float     ahead = -direction.z * FURTHEST;
    const float     length = glm::length(sideways);
    if (length < 1e-5f) return glm::vec2(0.0f);
    return length < ahead ? sideways / ahead : sideways / length;
}

} // namespace

EyeBehaviour::EyeBehaviour()
    : expressions{ {
        // In the order of EyeMood     upper  lower  slant  pupils blinking
        { "Calm",                      0.0f,  0.0f,   0.0f,  0.0f, 1.0f },
        { "Scared",                  -0.25f,  0.0f, -12.0f,  1.0f, 0.3f },
        { "Surprised",               -0.25f,  0.0f,   0.0f, -0.6f, 0.2f },
        { "Angry",                    0.22f, 0.25f,  28.0f, -0.5f, 0.5f },
        { "Sad",                      0.25f,  0.0f, -26.0f,  0.3f, 1.3f },
        { "Happy",                   -0.12f, 0.90f,  -8.0f,  0.4f, 1.2f },
        { "Suspicious",               0.28f, 0.70f,   8.0f, -0.3f, 0.5f },
        { "Sleepy",                   0.42f, 0.15f,  -8.0f,  0.0f, 1.6f } } }
{
}

void EyeBehaviour::lookAt(CEyes& eyes, const glm::vec3& point)
{
    eyes.lookTarget = point;
}

void EyeBehaviour::lookAhead(CEyes& eyes)
{
    eyes.lookTarget.reset();
}

void EyeBehaviour::setMood(CEyes& eyes, EyeMood mood, float seconds)
{
    eyes.mood     = mood;
    eyes.moodTime = seconds;
}

void EyeBehaviour::update(CEyes& eyes, const glm::vec3& position, const glm::quat& orientation,
                          float daylight, float dt)
{
    if (eyes.nextBlink < 0.0f)
    {
        // First time: the way it was placed is how it looks when nothing is going on
        eyes.restGaze  = { eyes.gazeDirection.x, eyes.gazeDirection.y };
        eyes.restLid   = eyes.upperLid = eyes.eyelidClosure;
        eyes.nextBlink = random(0.0f, 6.0f);
    }

    eyes.moodTime -= dt;
    if (eyes.moodTime <= 0.0f) setMood(eyes, EyeMood::Calm);
    const EyeExpression& expression = expressions[static_cast<std::size_t>(eyes.mood)];

    // Gaze
    constexpr float GLANCE_RATE = 16.0f;
    const glm::vec2 wantedGaze = eyes.lookTarget
        ? gazeTowards(glm::inverse(orientation) * (*eyes.lookTarget - position)) : eyes.restGaze;
    glm::vec2 gaze(eyes.gazeDirection.x, eyes.gazeDirection.y);
    approach(gaze, wantedGaze, GLANCE_RATE, dt);
    eyes.gazeDirection = { gaze.x, gaze.y };

    // Pupils take their time with the light, but not with a fright
    const float byLight = glm::mix(PUPILS_NIGHT, PUPILS_DAY, daylight);
    const float pupils  = expression.pupils > 0.0f ? glm::mix(byLight, PUPILS_WIDEST, expression.pupils)
                                                   : glm::mix(byLight, PUPILS_SMALLEST, -expression.pupils);
    approach(eyes.pupilDilation, pupils, eyes.mood == EyeMood::Calm ? 1.5f : 6.0f, dt);

    // Lids. The upper one makes way when looking up, and follows when looking down
    constexpr float LID_RATE = 12.0f;
    const float rest  = eyes.mood == EyeMood::Calm ? eyes.restLid : 0.0f;
    const float along = gaze.y > 0.0f ? -0.2f * gaze.y : -0.1f * gaze.y;
    approach(eyes.upperLid, std::max(expression.upperLid + rest + along, -0.25f), LID_RATE, dt);
    approach(eyes.lowerLid, expression.lowerLid, LID_RATE, dt);
    approach(eyes.lidSlant, glm::radians(expression.slant), LID_RATE, dt);

    eyes.eyelidClosure = glm::mix(eyes.upperLid, SHUT, blink(eyes, expression.blinking, dt));
}

/// How far a blink has the eyes shut at the moment, from 0 to 1.
float EyeBehaviour::blink(CEyes& eyes, float often, float dt)
{
    // Seconds. Lids fall faster than they rise
    constexpr float CLOSING = 0.07f, CLOSED = 0.04f, OPENING = 0.14f;

    eyes.nextBlink = std::max(eyes.nextBlink - dt * often, 0.0f);
    if (eyes.nextBlink > 0.0f) return 0.0f;

    eyes.blinkTime += dt;
    if (eyes.blinkTime < CLOSING)          return eyes.blinkTime / CLOSING;
    if (eyes.blinkTime < CLOSING + CLOSED) return 1.0f;

    const float opened = (eyes.blinkTime - CLOSING - CLOSED) / OPENING;
    if (opened < 1.0f) return 1.0f - opened;

    // Now and then, twice in a row
    eyes.blinkTime = 0.0f;
    eyes.nextBlink = random(0.0f, 1.0f) < 0.15f ? 0.1f : random(2.0f, 8.0f);
    return 0.0f;
}

float EyeBehaviour::random(float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(m_rng);
}
