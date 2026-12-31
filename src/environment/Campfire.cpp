#include "environment/Campfire.h"
#include "environment/Settings.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

CampfireKind loadCampfireKind(const std::string& path)
{
    CampfireKind kind;
    Settings file(path);
    if (Settings light = file.part("light"))
    {
        light.read("colour", kind.light.colour, 0.0f, 1.0f);
        light.read("brightness", kind.light.brightness, 0.0f, 20.0f);
        light.read("reach", kind.light.reach, 0.1f, 200.0f);
        light.read("core", kind.light.core, 0.1f, 50.0f);
        light.read("height", kind.light.height, 0.0f, 10.0f);
        light.read("flicker", kind.light.flicker, 0.0f, 1.0f);
    }
    if (Settings flames = file.part("flames"))
    {
        flames.read("count", kind.flames.count, 0, 500);
        flames.read("height", kind.flames.height, 0.0f, 20.0f);
        flames.read("width", kind.flames.width, 0.0f, 5.0f);
        flames.read("spread", kind.flames.spread, 0.0f, 10.0f);
        flames.read("seconds", kind.flames.seconds, 0.05f, 10.0f);
        flames.read("leans", kind.flames.leans, 0.0f, 1.0f);
    }
    if (Settings embers = file.part("embers"))
    {
        embers.read("count", kind.embers.count, 0, 500);
        embers.read("size", kind.embers.size, 0.0f, 1.0f);
        embers.read("rise", kind.embers.rise, 0.0f, 10.0f);
        embers.read("seconds", kind.embers.seconds, 0.05f, 20.0f);
    }
    file.read("crackle", kind.crackle, 0.0f, 1.0f);
    return kind;
}

float Campfire::chance(std::uint32_t which, std::int64_t round, std::uint32_t use) const
{
    std::uint32_t h = m_seed * 0x9E3779B9u ^ which * 0x85EBCA6Bu ^ static_cast<std::uint32_t>(round) * 0xC2B2AE35u ^ use * 0x27D4EB2Fu;
    h ^= h >> 16; h *= 0x7FEB352Du;
    h ^= h >> 15; h *= 0x846CA68Bu;
    h ^= h >> 16;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

float Campfire::flicker(const CampfireKind& kind, double time) const
{
    // Speeds that never fall into step with each other. The quick ones are weak, or it would look like a fault
    constexpr struct { double speed; float share; } WAVES[] = { { 2.3, 0.40f }, { 5.1, 0.28f }, { 9.7, 0.20f }, { 17.3, 0.12f } };
    float sum = 0.0f;
    for (std::uint32_t i = 0; i < std::size(WAVES); ++i)
        sum += WAVES[i].share * static_cast<float>(std::sin(time * WAVES[i].speed + chance(i, 0, 9) * glm::two_pi<double>()));
    return 1.0f + kind.light.flicker * sum;
}

PointLight Campfire::light(const CampfireKind& kind, double time) const
{
    // It also moves a little, and shadows with it
    const float     bright = flicker(kind, time);
    const glm::vec3 sways(0.05f * std::sin(time * 3.1 + m_seed), 0.25f * (bright - 1.0f), 0.05f * std::sin(time * 4.3 + m_seed));
    return { .place  = m_ground + m_scale * (glm::vec3(0.0f, kind.light.height, 0.0f) + sways),
             .reach  = kind.light.reach * m_scale,
             .colour = kind.light.colour * (kind.light.brightness * bright),
             .core   = kind.light.core * m_scale };
}

void Campfire::glow(const CampfireKind& kind, double time, const glm::vec2& wind, std::vector<Glow>& glows) const
{
    // A gale would blow the flames flat
    constexpr float STRONGEST = 6.0f;
    const float     speed = glm::length(wind);
    const glm::vec3 blows = speed > STRONGEST ? glm::vec3(wind.x, 0.0f, wind.y) * (STRONGEST / speed) : glm::vec3(wind.x, 0.0f, wind.y);
    const float     bright = flicker(kind, time);

    // Each burns out and starts again somewhere else. `round` counts how often
    const auto life = [&](std::uint32_t which, float seconds, std::int64_t& round)
    {
        const double turns = time / (seconds * (0.75 + 0.5 * chance(which, 0, 0))) + chance(which, 0, 1);
        round = static_cast<std::int64_t>(std::floor(turns));
        return static_cast<float>(turns - std::floor(turns));
    };

    // The bed
    constexpr float BED = 0.45f;
    glows.push_back({ .place = m_ground + glm::vec3(0.0f, 0.16f * m_scale, 0.0f), .size = BED * m_scale, .colour = glm::vec3(1.0f, 0.28f, 0.05f) * (0.55f * bright) });

    // And of the air around it
    glows.push_back({ .place = m_ground + glm::vec3(0.0f, 0.5f * m_scale, 0.0f), .size = 1.9f * m_scale, .colour = glm::vec3(1.0f, 0.42f, 0.12f) * (0.22f * bright), .cover = -1.0f });

    const CampfireKind::Flames& flames = kind.flames;
    for (int i = 0; i < flames.count; ++i)
    {
        std::int64_t round = 0;
        const float  age   = life(i, flames.seconds, round);
        const float  angle = chance(i, round, 2) * glm::two_pi<float>();
        const float  out   = std::sqrt(chance(i, round, 3));
        const float  high  = flames.height * (0.55f + 0.45f * chance(i, round, 4)) * (1.0f - 0.55f * out) * bright;

        // They draw together as they rise, and the wind gets hold of their tops
        const glm::vec3 side(std::cos(angle), 0.0f, std::sin(angle));
        const auto      at = [&](float when)
        {
            const float     up   = high * when * (1.35f - 0.35f * when);
            const float     sway = 0.05f * when * std::sin(static_cast<float>(i) * 2.4f + when * 7.0f);
            return side * (out * flames.spread * (1.0f - 0.75f * when)) + glm::vec3(-side.z, 0.0f, side.x) * sway
                 + blows * (flames.leans * when * when) + glm::vec3(0.0f, 0.12f + up, 0.0f);
        };
        const float     swells = glm::smoothstep(0.0f, 0.2f, age) * std::pow(1.0f - age, 0.55f);
        const float     size   = flames.width * (0.7f + 0.6f * chance(i, round, 5)) * swells;
        const glm::vec3 way    = glm::normalize(at(age + 0.05f) - at(age));
        const glm::vec3 colour = age < 0.45f ? glm::mix(glm::vec3(1.0f, 0.80f, 0.34f), glm::vec3(1.0f, 0.50f, 0.10f), age / 0.45f)
                                             : glm::mix(glm::vec3(1.0f, 0.50f, 0.10f), glm::vec3(0.80f, 0.14f, 0.02f), (age - 0.45f) / 0.55f);
        glows.push_back({ .place = m_ground + at(age) * m_scale, .size = size * m_scale, .along = way * (size * 1.9f * m_scale), .burnt = age,
                          .colour = colour, .cover = 0.6f });
    }

    const CampfireKind::Embers& embers = kind.embers;
    for (int i = 0; i < embers.count; ++i)
    {
        std::int64_t        round = 0;
        const std::uint32_t which = 1000 + i;
        const float         age   = life(which, embers.seconds, round), since = age * embers.seconds;
        const float         angle = chance(which, round, 2) * glm::two_pi<float>(), out = chance(which, round, 3);
        const float         whirl = angle + since * (chance(which, round, 6) * 6.0f - 3.0f);
        glm::vec3 place = glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * (0.2f * out + 0.18f * since)
                        + glm::vec3(std::cos(whirl), 0.0f, std::sin(whirl)) * (0.10f * since)
                        + blows * (0.16f * since * since);
        place.y = 0.3f + embers.rise * (0.6f + 0.8f * chance(which, round, 4)) * since * (1.0f - 0.25f * age);
        const float fades = glm::smoothstep(0.0f, 0.05f, age) * (1.0f - age) * (0.75f + 0.25f * std::sin(since * 23.0f + angle));
        glows.push_back({ .place = m_ground + place * m_scale, .size = embers.size * 5.0f * m_scale, .colour = glm::vec3(1.0f, 0.45f, 0.10f) * (2.2f * fades) });
    }
}
