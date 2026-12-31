/**
 * @file HUD.h
 * @brief Heads-Up Display (HUD) data container and rendering manager.
 * 
 * Shows the map in its lit frame, with the direction on it, and an on-screen joystick.
 */

#pragma once

#include <SFML/Graphics.hpp>
#include <string>
#include <utility>
#include "core/Assets.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

class Minimap;

/**
 * @brief Telemetry and state snapshot passed from the scene/engine to feed HUD displays.
 */
struct HUD_Data
{
    sf::Vector2i mousePos;           ///< Current screen-space pixel coordinates of mouse/touch pointer.
    bool leftMousePressed;          ///< State flag for primary mouse button or active touch press.
    float heading = 0.f;             ///< Degrees clockwise from north.
    const Minimap* map = nullptr;    ///< The map to show, or nullptr for none.
};

/**
 * @brief Heads-Up Display overlay manager handling tactical indicators, navigation elements, and controls.
 */
class HUD 
{
public:

    /**
     * @brief Constructs HUD layout configured for the current display resolution.
     * @param windowSize Target window width and height dimensions in pixels.
     */
    HUD(const sf::Vector2u& windowSize);

    /**
     * @brief Updates active HUD elements, touch joystick drag states, and dynamic textures.
     * @param window SFML render window target used for input coordinate conversions.
     * @param hudData Fresh frame snapshot containing entity telemetry and UI state flags.
     */
    void update(sf::RenderWindow& window, const HUD_Data& hudData);

    /**
     * @brief Retrieves normalized input displacement vector from virtual joystick.
     * @return 2D vector offset normalized between [-1.0, 1.0] per axis.
     */
    sf::Vector2f getJoystickAxis() const;

    /**
     * @brief Draws HUD visual overlays over the bound framebuffer.
     * @param renderer 2D renderer, between its `begin()` and `end()` calls.
     * @param targetSize Size of the framebuffer in pixels.
     */
    void render(Renderer2D& renderer, sf::Vector2u targetSize);

private:

    /**
     * @brief Configures sprite alignments, textures, and positioning relative to viewport size.
     * @param windowSize Resolution bounds used to anchor HUD elements.
     */
    void init(const sf::Vector2u& windowSize);

    /** @brief The name of a direction, such as "NE", and its whole degrees from 0 to 359. */
    static std::pair<std::string, int> direction(float degrees);

    /** @brief Draws the map in the corner, and the direction on it. */
    void drawMap(Renderer2D& renderer, sf::Vector2u targetSize) const;

    float          m_heading = 0.f;   ///< Degrees clockwise from north.
    const Minimap* m_map = nullptr;

    // Virtual Joystick Controls
    sf::CircleShape m_joystickBase;          ///< Base circular perimeter shape for virtual analog stick.
    sf::CircleShape m_joystickKnob;          ///< Movable thumb knob indicator for virtual analog stick.
    
    bool            m_isDragging = false;    ///< `true` if cursor/finger is actively manipulating joystick knob.
    bool            m_joystickVisible = false;///< `true` if virtual joystick overlay is displayed on-screen.
    sf::Vector2f    m_basePos;               ///< Screen-space center coordinates of joystick base.
    float           m_currentBaseRadius;     ///< Pixel radius of joystick outer constraint ring.
    float           m_currentKnobRadius;     ///< Pixel radius of central joystick draggable knob.
};