/**
 * @file MapText.h
 * @brief Words on a map, with a pale rim so that they can be read on anything.
 */

#pragma once

#include <SFML/Graphics.hpp>
#include <string>

class Renderer2D;

namespace MapText
{
    inline const sf::Color INK(29, 43, 54);

    /// The words as they are drawn, for finding out how much room they take.
    sf::Text of(const std::string& words, float height, float unit);

    /**
     * @param place Pixels of the top left corner.
     * @param height Of the letters, in pixels of a screen 1080 high.
     * @param unit Pixels of this screen for one of those.
     */
    void write(Renderer2D& renderer, const std::string& words, sf::Vector2f place, float height, float unit, sf::Color colour = INK);
}
