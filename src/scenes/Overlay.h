/**
 * @file Overlay.h
 * @brief The window with settings and readings for trying things out, opened with F12.
 */

#pragma once

#include "ecs/SoAEntityManager.hpp"

#include <functional>
#include <glm/glm.hpp>
#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>

class AmbientOcclusion;
class EntityManager;
class Orbs;
class PlayedCharacter;
class SeaSounds;
class Weather;
namespace Astro { struct State; }

/**
 * @brief Renders ImGui diagnostic overlays, performance counters, and tweak menus.
 */
class Overlay
{
public:
    /** @brief The calendar, clock and place of the game. */
    struct Date
    {
        double& timeOfDay; ///< Hours.
        int&    year;
        int&    month;
        int&    day;
        float&  latitude;  ///< Degrees.
        float&  longitude; ///< Degrees.
    };

    /** @brief What it shows and changes, all of which must outlive it, and what it can ask for. */
    struct Parts
    {
        EntityManager&         entities;
        const SoAEntityHandle& player;
        const SoAEntityHandle& camera;
        Orbs&                  orbs;
        PlayedCharacter&       played;
        AmbientOcclusion&      ambientOcclusion;
        SeaSounds&             seaSounds;
        Weather&               weather;
        float&                 windSpeed;
        sf::Vector2f&          windDirection;
        float&                 cloudCover;
        Date                   date;
        const Astro::State&    sky;
        const float&           fps;
        const sf::Vector2i&    mouse; ///< In pixels.
        const sf::Vector3f&    home;

        std::function<void(int kind)>                   becomeCharacter;
        std::function<void()>                           changeDate; ///< Called once the date or the place is another.
        std::function<glm::vec3()>                      playerFace;
        std::function<sf::Vector3f(sf::Vector2i pixel)> screenToWorld;
    };

    explicit Overlay(Parts parts);

    Overlay(const Overlay&) = delete;
    Overlay& operator=(const Overlay&) = delete;

    /** @brief Shows the window for this frame. */
    void draw();

    // Whoever draws the picture asks for these
    bool m_drawGrid               = true;  ///< Toggle visibility of coordinate reference grid.
    bool m_drawHexGrid            = false; ///< Toggle visibility of tactical hex cell grid lines.
    bool m_drawTextures           = true;  ///< Toggle surface texture sampling vs untextured debug shading.
    bool m_drawCollision          = false; ///< Toggle rendering of entity collision boundaries.
    bool m_debugShowShadowMap     = false; ///< Debug flag to display shadow map texture array on HUD.
    bool m_debugShowCascadeColors = false; ///< Debug flag tinting terrain fragments by cascade index.
    bool m_debugShowSSAOBlur      = false; ///< Debug flag to display blurred SSAO texture on screen.

private:
    Parts m_parts;
};
