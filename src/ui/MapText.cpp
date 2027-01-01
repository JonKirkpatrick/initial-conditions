#include "ui/MapText.h"
#include "core/Assets.h"
#include "ui/Renderer2D.h"

#include <algorithm>
#include <cmath>

sf::Text MapText::of(const std::string& words, float height, float unit)
{
    return sf::Text(Assets::Instance().getFont("Good"), sf::String::fromUtf8(words.begin(), words.end()), static_cast<unsigned>(std::round(height * unit)));
}

void MapText::write(Renderer2D& renderer, const std::string& words, sf::Vector2f place, float height, float unit, sf::Color colour)
{
    sf::Text text = of(words, height, unit);
    place = { std::round(place.x), std::round(place.y) };
    text.setFillColor(sf::Color(255, 255, 255, 110));
    for (const sf::Vector2f offset : { sf::Vector2f(-1, 0), sf::Vector2f(1, 0), sf::Vector2f(0, -1), sf::Vector2f(0, 1) })
    {
        text.setPosition(place + offset * std::max(unit, 1.0f));
        renderer.draw(text);
    }
    text.setPosition(place);
    text.setFillColor(colour);
    renderer.draw(text);
}
