/**
 * @file PanelStyle.h
 * @brief How ImGui looks where the player reads and writes in it, as opposed to the F12 overlay.
 */

#pragma once

#include "thirdparty/imgui/imgui.h"

#include <SFML/Graphics/Color.hpp>

/**
 * @brief Large rounded letters in the game's colours, for as long as it exists.
 */
class PanelStyle
{
public:
    /** @param alpha How opaque the panel is. */
    PanelStyle(ImFont* font, float alpha);
    ~PanelStyle();

    PanelStyle(const PanelStyle&) = delete;
    PanelStyle& operator=(const PanelStyle&) = delete;

    static ImVec4 toImGui(const sf::Color& colour, float alpha = 1.0f);
};
