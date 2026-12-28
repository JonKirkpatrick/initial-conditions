#include "environment/Weather.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

float between(std::mt19937& rng, float low, float high)
{
    return std::uniform_real_distribution<float>(low, high)(rng);
}

float angleOf(const glm::vec2& direction)
{
    return std::atan2(direction.y, direction.x);
}

// Kinds that a kind can turn into
const std::array<std::vector<int>, Weather::KINDS.size()> NEXT{ {
    { 1, 1, 2 },       // Calm and clear
    { 0, 2, 2, 3 },    // Fair
    { 1, 1, 3, 4 },    // Fresh
    { 1, 2, 4, 4 },    // Cloudy
    { 3, 3, 5, 5 },    // Overcast
    { 4, 4, 2 },       // Gale
} };

} // namespace

Weather::Weather(unsigned int seed)
    : m_rng(seed)
{
}

void Weather::hold()
{
    m_isTurning = false;
    m_age       = 0.0f;
    m_length    = between(m_rng, 150.0f, 360.0f);
}

void Weather::headFor(int kind, float seconds)
{
    // The wind turns with it, though seldom right round
    const float turned = angleOf(m_last.windDirection) + std::normal_distribution<float>(0.0f, 0.6f)(m_rng);

    m_kind      = kind;
    m_from      = m_last;
    m_to        = { { std::cos(turned), std::sin(turned) },
                    between(m_rng, KINDS[kind].wind.x, KINDS[kind].wind.y),
                    between(m_rng, KINDS[kind].clouds.x, KINDS[kind].clouds.y) };
    m_isTurning = true;
    m_age       = 0.0f;
    m_length    = std::max(seconds, 0.1f);
}

void Weather::update(float dt, Now& now)
{
    if (!m_hasBegun || !(now == m_last))
    {
        // Someone else has set it. Call it by the kind that is closest
        const auto off = [&](const Kind& kind)
        {
            const auto outside = [](float value, const glm::vec2& range) { return std::max({ range.x - value, value - range.y, 0.0f }); };
            return outside(now.windSpeed, kind.wind) / 10.0f + outside(now.cloudCover, kind.clouds);
        };
        m_kind = static_cast<int>(std::min_element(KINDS.begin(), KINDS.end(), [&](const Kind& a, const Kind& b) { return off(a) < off(b); }) - KINDS.begin());
        m_hasBegun = true;
        m_last     = now;
        hold();
        return;
    }

    if (!m_isTurning && !changesByItself) return;
    m_age += dt * pace;

    if (!m_isTurning)
    {
        if (m_age < m_length) return;
        const std::vector<int>& next = NEXT[m_kind];
        headFor(next[std::uniform_int_distribution<size_t>(0, next.size() - 1)(m_rng)], between(m_rng, 90.0f, 200.0f));
        return;
    }

    // The wind comes first, and the clouds follow it
    const float share  = std::min(m_age / m_length, 1.0f);
    const float wind   = glm::smoothstep(0.0f, 0.85f, share);
    const float clouds = glm::smoothstep(0.1f, 1.0f, share);

    const float from  = angleOf(m_from.windDirection);
    const float turn  = std::remainder(angleOf(m_to.windDirection) - from, 6.2831853f); // The short way round
    const float angle = from + turn * wind;
    now.windDirection = { std::cos(angle), std::sin(angle) };
    now.windSpeed     = glm::mix(m_from.windSpeed, m_to.windSpeed, wind);
    now.cloudCover    = glm::mix(m_from.cloudCover, m_to.cloudCover, clouds);
    m_last = now;
    if (share >= 1.0f) hold();
}
