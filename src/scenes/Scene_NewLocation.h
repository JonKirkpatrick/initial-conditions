/**
 * @file Scene_NewLocation.h
 * @brief A map of the world, to pick a region on and have Landfall make a location of it.
 */

#pragma once

#include "environment/Locations.h"
#include "environment/WorldMap.h"
#include "scenes/LocationBuilder.h"
#include "scenes/Scene.h"

#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>
#include <optional>
#include <string>

/**
 * @brief Drag the map, zoom in, draw a region, name it, and build it.
 *
 * Leaving goes back to the menu, and what is being made goes on.
 */
class Scene_NewLocation : public Scene
{
public:
    Scene_NewLocation(GameEngine& game, std::shared_ptr<LocationBuilder> builder);

    void update() override;
    void sRender() override;
    void sDoAction(const Action& action) override;
    void sPad(const PadState& pad) override { m_pad = pad; }
    bool isTyping() const override;
    void onEnter() override;
    void onExit() override;

private:
    enum class Drag { None, Map, Drawing, Region };

    void onEnd() override {}

    /// @name The map
    /// @{
    glm::dvec2 mapSize() const; ///< In pixels, beside the panel.
    float panelWidth() const;
    void movePad(float dt);
    void paintLand();
    void drawGrid(Renderer2D& renderer);
    void drawTowns(Renderer2D& renderer);
    void drawRegions(Renderer2D& renderer);
    void frame(Renderer2D& renderer, const std::array<double, 4>& outline, float thick, sf::Color fill);
    void write(Renderer2D& renderer, const std::string& words, sf::Vector2f place, float height, sf::Color colour = sf::Color(29, 43, 54));
    /// @}

    /// @name The region
    /// @{
    void press(glm::dvec2 pixel);
    void point(glm::dvec2 pixel);
    void choose(glm::dvec2 from, glm::dvec2 to); ///< From one corner to the other. It grows from where the drag began.
    void placeInMiddle();                        ///< One of an ordinary size, for those without a mouse.
    void changed();                              ///< It has moved or grown.
    bool isInRegion(glm::dvec2 place) const;
    void build();
    /// @}

    /// @name The panel
    /// @{
    void drawPanel();
    void drawLandfall();                         ///< While it is not there, or being downloaded.
    void drawSearch();
    void drawChoice();
    void drawWork();
    /// @}

    std::shared_ptr<LocationBuilder> m_builder;
    std::string       m_missing;             ///< Why there is no map, or empty.
    WorldMap          m_world;
    MapView           m_view;
    std::optional<MapView>    m_painted;     ///< The view that the picture of the land shows.
    std::vector<std::uint8_t> m_pixels;
    sf::Texture       m_landPicture;

    std::optional<Region> m_region;          ///< The one being chosen.
    bool              m_isNamed    = false;  ///< By the player. Until then it is called after the nearest town.
    bool              m_isDrawing  = false;  ///< The next drag draws a region.
    Drag              m_drag       = Drag::None;
    glm::dvec2        m_dragFrom{ 0.0 };     ///< Latitude and longitude, or the pixel for the map.
    glm::dvec2        m_regionFrom{ 0.0 };   ///< Where the region was when it was picked up.
    glm::dvec2        m_mouse{ 0.0 };
    std::string       m_search;

    PadState          m_pad;
    float             m_lastTime = 0.0f;
    std::function<void()> m_next;            ///< To another scene, once this frame has been drawn.
};
