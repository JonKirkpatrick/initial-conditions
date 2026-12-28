#include "scenes/CharacterSelect.h"

#include "core/Assets.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>

namespace {

const glm::vec3 UP(0.0f, 1.0f, 0.0f);

/// Place on the screen in pixels.
sf::Vector2f onScreen(const glm::vec3& point, sf::Vector2u size, const glm::mat4& viewProjection)
{
    const glm::vec4 clip = viewProjection * glm::vec4(point, 1.0f);
    const float     w    = std::max(clip.w, 0.001f);
    return { (clip.x / w * 0.5f + 0.5f) * float(size.x), (0.5f - clip.y / w * 0.5f) * float(size.y) };
}

} // namespace

void CharacterSelect::begin(std::vector<Candidate> candidates, const glm::vec3& centre, glm::vec2 towards)
{
    m_candidates = std::move(candidates);
    m_centre     = centre;
    m_towards    = glm::normalize(towards);
    m_chosen     = static_cast<int>(m_candidates.size()) / 2;

    const float middle = (static_cast<float>(m_candidates.size()) - 1.0f) * 0.5f;
    for (std::size_t i = 0; i < m_candidates.size(); ++i)
    {
        Candidate& candidate = m_candidates[i];
        candidate.spot = glm::vec2(centre.x, centre.z) + right() * ((static_cast<float>(i) - middle) * SPACING);
        candidate.control.reset(m_towards);
        candidate.control.settings.jumpKick = 3.0f; // Metres per second. Little hops
    }
}

void CharacterSelect::step(int by)
{
    const int count = static_cast<int>(m_candidates.size());
    if (count > 0) choose(((m_chosen + by) % count + count) % count);
}

void CharacterSelect::choose(int index)
{
    if (isConfirmed() || index == m_chosen || index < 0 || index >= static_cast<int>(m_candidates.size())) return;
    m_chosen      = index;
    m_sinceChosen = 0.0f;
}

void CharacterSelect::confirm()
{
    if (hasBegun() && !isConfirmed()) m_sinceConfirmed = 0.0f;
}

void CharacterSelect::update(float dt)
{
    if (!hasBegun()) return;
    m_sinceChosen += dt;
    if (isConfirmed()) m_sinceConfirmed += dt;

    constexpr float SHARE = 0.3f; // Of the way to the chosen one
    const float goal = glm::dot(m_candidates[m_chosen].spot - glm::vec2(m_centre.x, m_centre.z), right()) * SHARE;
    m_pan += (goal - m_pan) * (1.0f - std::exp(-3.0f * dt));
}

CharacterControl::Wish CharacterSelect::wish(int index, const glm::vec3& position) const
{
    const Candidate& candidate = m_candidates[index];
    CharacterControl::Wish wish;
    wish.facing = m_towards;

    // Back to its place, if anything pushed it away
    constexpr float AWAY = 0.35f; // Metres
    const glm::vec2 back = candidate.spot - glm::vec2(position.x, position.z);
    if (glm::length(back) > AWAY) wish.way = glm::normalize(back) * 0.3f;

    if (index == m_chosen)
    {
        constexpr float EVERY = 0.9f, HELD = 0.42f; // Seconds
        wish.jump = std::fmod(m_sinceChosen, EVERY) < HELD;
    }
    else
    {
        // Half turned to the one that shows off
        constexpr float TURNED = 0.45f;
        const glm::vec2 side = glm::normalize(m_candidates[m_chosen].spot - candidate.spot);
        wish.facing = glm::normalize(glm::mix(m_towards, side, TURNED));
    }
    return wish;
}

glm::vec3 CharacterSelect::lookTarget(int index, const std::function<glm::vec3(int)>& positionOf) const
{
    if (index != m_chosen) return positionOf(m_chosen);
    return m_centre + glm::vec3(m_towards.x, 0.0f, m_towards.y) * DISTANCE + UP;
}

glm::vec3 CharacterSelect::lookPoint() const
{
    constexpr float HEIGHT = 0.72f; // Metres
    const glm::vec2 side = right() * m_pan;
    return m_centre + glm::vec3(side.x, HEIGHT, side.y);
}

glm::vec3 CharacterSelect::cameraPosition(float aspect) const
{
    constexpr float WIDE = 16.0f / 9.0f, HIGHER = 0.3f; // Metres above the point it looks at
    const float distance = DISTANCE * std::max(WIDE / std::max(aspect, 0.1f), 1.0f);
    return lookPoint() + glm::vec3(m_towards.x * distance, HIGHER, m_towards.y * distance);
}

glm::quat CharacterSelect::cameraOrientation(const glm::vec3& position) const
{
    return glm::quatLookAt(glm::normalize(lookPoint() - position), UP);
}

int CharacterSelect::at(sf::Vector2f pixel, sf::Vector2u size, const glm::mat4& viewProjection) const
{
    for (std::size_t i = 0; i < m_candidates.size(); ++i)
    {
        const glm::vec3 feet(m_candidates[i].spot.x, m_centre.y, m_candidates[i].spot.y);
        const glm::vec2 edge = right() * (SPACING * 0.45f);
        const sf::Vector2f top   = onScreen(feet + UP * 1.6f, size, viewProjection);
        const sf::Vector2f below = onScreen(feet - UP * 0.6f, size, viewProjection);
        const float reach = onScreen(feet + glm::vec3(edge.x, 0.0f, edge.y), size, viewProjection).x - below.x;
        if (std::abs(pixel.x - below.x) < reach && pixel.y > top.y && pixel.y < below.y) return static_cast<int>(i);
    }
    return -1;
}

void CharacterSelect::draw(Renderer2D& renderer, sf::Vector2u size, const glm::mat4& viewProjection) const
{
    const float scale = static_cast<float>(size.y) / 1080.0f;
    const auto  write = [&](const std::string& words, sf::Vector2f centre, float height, const sf::Color& colour)
    {
        sf::Text text(Assets::Instance().getFont("Good"), sf::String::fromUtf8(words.begin(), words.end()),
                      static_cast<unsigned>(std::lround(height * scale)));
        text.setPosition({ std::round(centre.x - text.getLocalBounds().size.x * 0.5f), std::round(centre.y) });
        const float drop = std::max(std::round(3.0f * scale), 1.0f);
        sf::Text shadow = text;
        shadow.move({ drop, drop });
        shadow.setFillColor(Theme::color("shadow-strong"));
        renderer.draw(shadow);
        text.setFillColor(colour);
        renderer.draw(text);
    };

    const float middle = static_cast<float>(size.x) * 0.5f;
    write("Who are you?", { middle, 70.0f * scale }, 76.0f, Theme::color("major-title"));

    for (std::size_t i = 0; i < m_candidates.size(); ++i)
    {
        const Candidate& candidate = m_candidates[i];
        const bool       isChosen  = static_cast<int>(i) == m_chosen;
        const sf::Color& colour    = Theme::color(isChosen ? "active" : "normal");

        constexpr float GROWING = 0.15f; // Seconds
        const float grown  = isChosen ? std::min(m_sinceChosen / GROWING, 1.0f) : 0.0f;
        const float height = glm::mix(40.0f, 58.0f, grown);

        const glm::vec3    feet(candidate.spot.x, m_centre.y, candidate.spot.y);
        const sf::Vector2f place = onScreen(feet, size, viewProjection) + sf::Vector2f(0.0f, 50.0f * scale);
        write(candidate.name, place, height, colour);
        if (!candidate.nickname.empty())
            write("\"" + candidate.nickname + "\"", place + sf::Vector2f(0.0f, (height + 14.0f) * scale), height * 0.6f, colour);
    }

    write("A / D   choose          Space   play          Esc   back", { middle, float(size.y) - 70.0f * scale }, 28.0f,
          Theme::color("normal"));
}
