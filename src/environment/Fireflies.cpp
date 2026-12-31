#include "environment/Fireflies.h"
#include "environment/Settings.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

FirefliesKind loadFirefliesKind(const std::string& path)
{
    FirefliesKind kind;
    Settings file(path);
    file.read("most", kind.most, 0, 5000);
    file.read("range", kind.range, 5.0f, 200.0f);
    file.read("size", kind.size, 0.0f, 5.0f);
    file.read("colour", kind.colour, 0.0f, 1.0f);
    file.read("brightness", kind.brightness, 0.0f, 20.0f);
    file.read("flash", kind.flash, 0.05f, 60.0f);
    file.read("pause", kind.pause, 0.0f, 600.0f);
    file.read("height", kind.height, 0.0f, 50.0f);
    file.read("drifts", kind.drifts, 0.0f, 20.0f);
    file.read("wind", kind.wind, 0.0f, 100.0f);
    if (kind.wind.y <= kind.wind.x) kind.wind.y = kind.wind.x + 0.1f;
    if (Settings places = file.part("places"))
    {
        for (const std::string& name : places.names())
        {
            const auto known = std::ranges::find(COVER_NAMES, name);
            if (known != COVER_NAMES.end()) places.read(name, kind.places[known - COVER_NAMES.begin()], 0.0f, 1.0f);
            else std::cerr << path << ": there is no cover called " << name << std::endl;
        }
    }
    return kind;
}

Fireflies::Fireflies(const FirefliesKind& kind, unsigned int seed) : m_kind(kind), m_flies(kind.most), m_rng(seed)
{
    std::uniform_real_distribution<float> any(0.0f, 1.0f);
    for (Firefly& fly : m_flies)
    {
        fly.home   = glm::vec2(any(m_rng), any(m_rng)) * (2.0f * m_kind.range);
        fly.luck   = any(m_rng);
        fly.shy    = any(m_rng);
        fly.height = glm::mix(m_kind.height.x, m_kind.height.y, any(m_rng) * any(m_rng)); // Most keep low
        fly.pause  = glm::mix(m_kind.pause.x, m_kind.pause.y, any(m_rng));
        fly.phase  = any(m_rng);
    }
}

float Fireflies::share(const FirefliesKind& kind, float daylight, float windSpeed)
{
    constexpr float LAST = 0.35f, ALL = 0.08f; // Daylight as the sun sets, and four degrees below the horizon
    return (1.0f - glm::smoothstep(ALL, LAST, daylight)) * (1.0f - glm::smoothstep(kind.wind.x, kind.wind.y, windSpeed));
}

int Fireflies::living() const
{
    return static_cast<int>(std::ranges::count_if(m_flies, [](const Firefly& fly) { return fly.lives.value_or(false); }));
}

void Fireflies::update(float dt, const glm::vec2& player, float daylight, float windSpeed, const Ground& ground)
{
    m_time += dt;
    m_glows.clear();
    const float out = share(m_kind, daylight, windSpeed);
    if (out <= 0.0f) return;

    const float across = 2.0f * m_kind.range;
    for (Firefly& fly : m_flies)
    {
        // Left behind on one side, it turns up on the other
        const glm::vec2 steps = glm::round((player - fly.home) / across);
        if (steps != glm::vec2(0.0f))
        {
            fly.home += steps * across;
            fly.lives.reset();
        }
        if (!fly.lives)
        {
            const std::optional<float> suits = ground.suits(fly.home.x, fly.home.y);
            if (suits) fly.lives = fly.luck < *suits;
        }
        if (!fly.lives.value_or(false)) continue;

        // Those that come out last are still dim
        constexpr float DIM = 0.1f;
        const float     isOut = glm::clamp((out - fly.shy * (1.0f - DIM)) / DIM, 0.0f, 1.0f);
        const double    turns = m_time / (m_kind.flash + fly.pause) + fly.phase;
        const float     since = static_cast<float>(turns - std::floor(turns)) * (m_kind.flash + fly.pause) / m_kind.flash; // 0 to 1 while it shines
        if (isOut <= 0.0f || since >= 1.0f) continue;

        const float     t = static_cast<float>(std::fmod(m_time, 7200.0)), way = fly.phase * glm::two_pi<float>();
        const glm::vec2 place = fly.home + m_kind.drifts * 0.5f
                                    * glm::vec2(std::sin(t * 0.31f + way) + std::sin(t * 0.73f + way * 5.0f), std::cos(t * 0.27f + way * 3.0f) + std::sin(t * 0.67f + way * 7.0f));
        const float     away  = glm::distance(place, player);
        const float     fades = 1.0f - glm::smoothstep(0.7f, 1.0f, away / m_kind.range);
        const float     light = glm::smoothstep(0.0f, 0.2f, since) * (1.0f - glm::smoothstep(0.35f, 1.0f, since)) * isOut * fades;
        if (light <= 0.0f) continue;

        // It climbs a little while it shines
        constexpr float CLIMBS = 0.35f;
        const float     height = fly.height + 0.15f * std::sin(t * 0.9f + way * 2.0f) + CLIMBS * since * since;
        m_glows.push_back({ .place  = { place.x, ground.heightAt(place.x, place.y) + std::max(height, 0.15f), place.y },
                            .size   = m_kind.size,
                            .colour = m_kind.colour * (m_kind.brightness * light) });
    }
}
