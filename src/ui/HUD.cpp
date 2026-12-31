#include "ui/HUD.h"
#include <SFML/System.hpp>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/gtc/constants.hpp>
#include "core/Assets.h"
#include "core/Action.hpp"
#include "renderer/Minimap.h"
#include "ui/Theme.h"

namespace {

constexpr std::size_t ROUND = 12; // Points of each round end of the label

} // namespace

HUD::HUD(const sf::Vector2u& windowSize)
{
    init(windowSize);
}

void HUD::init(const sf::Vector2u& windowSize)
{
    float refHeight = 1080.f;
    float scale = static_cast<float>(windowSize.y) / refHeight;

    // 2. Scale your radii
    float baseRadius = 100.f * scale; // Original was m_baseRadius
    float knobRadius = 40.f * scale;
    unsigned int smoothness = static_cast<unsigned int>(10 + baseRadius / 2.f);

    m_joystickBase.setRadius(baseRadius);
    m_joystickBase.setOrigin({baseRadius, baseRadius});
    m_joystickBase.setPointCount(smoothness);
    m_joystickBase.setFillColor(Theme::color("hud-base"));
    m_joystickBase.setOutlineThickness(4.f * scale);
    m_joystickBase.setOutlineColor(Theme::color("hud-outline"));
    
    m_joystickKnob.setRadius(knobRadius);
    m_joystickKnob.setOrigin({knobRadius, knobRadius});
    m_joystickKnob.setPointCount(smoothness);
    m_joystickKnob.setFillColor(Theme::color("hud-knob"));

    // 3. Position relative to window edges (e.g., Bottom-Right)
    m_basePos.x = windowSize.x * 0.85f; 
    m_basePos.y = windowSize.y * 0.85f;

    m_joystickBase.setPosition(m_basePos);
    m_joystickKnob.setPosition(m_basePos);
    
    // Store these scaled values for use in update() logic
    m_currentBaseRadius = baseRadius;
    m_currentKnobRadius = knobRadius;

}

void HUD::update(sf::RenderWindow& window, const HUD_Data& data)
{
    std::vector<Action> actions;
    sf::Vector2i mouseI = data.mousePos;
    sf::Vector2f mousePos = window.mapPixelToCoords(mouseI);
    m_heading = data.heading;
    m_map     = data.map;

    sf::Vector2f output(0.f, 0.f);

    if (data.leftMousePressed)
    {
        if (!m_isDragging)
        {
            sf::Vector2f diff = mousePos - m_joystickKnob.getPosition();
            float distSq = diff.x * diff.x + diff.y * diff.y;
            if (distSq < m_currentKnobRadius * m_currentKnobRadius) { m_isDragging = true; }
        }

        if (m_isDragging)
        {
            sf::Vector2f diff = mousePos - m_basePos;
            float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y);

            if (dist <= m_currentBaseRadius)
            {
                m_joystickKnob.setPosition(mousePos);
                output = diff / m_currentBaseRadius; // Value between 0 and 1
            }
            else
            {
                sf::Vector2f unitDir = diff / dist;
                m_joystickKnob.setPosition(m_basePos + unitDir * m_currentBaseRadius);
                output = unitDir; // Value is 1 (max tilt)
            }
        }
    }
    else
    {
        m_isDragging = false;
        m_joystickKnob.setPosition(m_basePos);
    }
}

std::pair<std::string, int> HUD::direction(float degrees)
{
    constexpr std::array<const char*, 8> NAMES{ "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const int whole = (static_cast<int>(std::lround(degrees)) % 360 + 360) % 360;
    return { NAMES[static_cast<std::size_t>((whole + 22) / 45 % 8)], whole };
}

void HUD::drawMap(Renderer2D& renderer, sf::Vector2u targetSize) const
{
    if (m_map == nullptr) return;
    const sf::Vector2f size(m_map->size());
    const float        margin = m_map->margin(), pixel = static_cast<float>(targetSize.y) / 1080.f;

    // Its glow reaches the corner of the screen
    const sf::Vector2f place(static_cast<float>(targetSize.x) - size.x, 0.f);
    renderer.drawRenderedTexture(m_map->texture(), { place, size });

    // The direction, at its top. The letters and the number each keep their place
    const auto colour = [&](MapColours::Part part, float opacity)
    {
        const glm::vec4 c = m_map->colours().parts[part] * 255.f;
        return sf::Color(static_cast<std::uint8_t>(c.r), static_cast<std::uint8_t>(c.g), static_cast<std::uint8_t>(c.b), static_cast<std::uint8_t>(opacity * 255.f));
    };
    const sf::Vector2f half(52.f * pixel, 13.f * pixel), middle(place.x + size.x * 0.5f, margin + 8.f * pixel + half.y);
    sf::ConvexShape label(2 * ROUND);
    for (std::size_t i = 0; i < 2 * ROUND; ++i)
    {
        const bool  isRight = i < ROUND;
        const float angle   = glm::pi<float>() * (static_cast<float>(i % ROUND) / static_cast<float>(ROUND - 1) + (isRight ? -0.5f : 0.5f));
        label.setPoint(i, { (isRight ? half.x - half.y : half.y - half.x) + half.y * std::cos(angle), half.y * std::sin(angle) });
    }
    label.setPosition(middle);
    label.setFillColor(colour(MapColours::Label, 0.85f));
    renderer.draw(label);

    const auto [name, degrees] = direction(m_heading);
    const auto write = [&](const sf::String& words, float x)
    {
        sf::Text text(Assets::Instance().getFont("Good"), words, static_cast<unsigned int>(std::lround(16.f * pixel)));
        const sf::FloatRect bounds = text.getLocalBounds();
        text.setOrigin({ bounds.position.x + bounds.size.x * 0.5f, 0.f });
        text.setPosition({ std::round(middle.x + x * pixel), std::round(middle.y - 10.f * pixel) });
        text.setFillColor(colour(MapColours::Text, 1.f));
        renderer.draw(text);
    };
    write(name, -26.f);
    write(sf::String(std::to_string(degrees)) + sf::String(U'\u00B0'), 20.f);
}

sf::Vector2f HUD::getJoystickAxis() const
{
    if (!m_isDragging) return { 0.f, 0.f };
    sf::Vector2f diff = m_joystickKnob.getPosition() - m_basePos;
    return diff / m_currentBaseRadius; // Normalize to range [-1, 1]
}

void HUD::render(Renderer2D& renderer, sf::Vector2u targetSize)
{
    // Joystick — only when visible
    if (m_joystickVisible) {
        renderer.draw(m_joystickBase);
        renderer.draw(m_joystickKnob);
    }

    drawMap(renderer, targetSize);
}
