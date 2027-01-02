/**
 * @file Scene_Menu.h
 * @brief Main menu scene implementation for application navigation and scene selection.
 * 
 * Provides interactive main menu functionality featuring keyboard/mouse selection,
 * hover time tracking, background texture rendering, and scene transition routing.
 */

#pragma once

#include "environment/Locations.h"
#include "scenes/LandmarkBuilder.h"
#include "scenes/LandmarkQueue.h"
#include "scenes/LocationBuilder.h"
#include "scenes/Scene.h"
#include "scenes/SharedLibrary.h"
#include "ecs/EntityManager.hpp"

#include <memory>
#include <deque>
#include <functional>
#include <vector>
#include <optional>
#include <map>
#include <SFML/Graphics.hpp>
           
/**
 * @brief Main menu scene managing menu items, navigation states, and scene switching.
 */
class Scene_Menu : public Scene
{

protected:
    std::string                 m_title;            ///< Title text displayed at the top of the menu.
    struct Item
    {
        std::string           label;
        std::function<void()> pick;                 ///< What it does.
    };
    bool                        m_hasTools = false; ///< Players only get what they need to play.
    std::vector<Item>           m_items;            ///< The main menu, or the locations for a new game.
    size_t                      m_firstShown = 0;   ///< Of the items, if there are more than fit.
    enum class Page { Main, NewGame, Landmarks, Delete, Sure };
    Page                        m_page = Page::Main; ///< What the items are.
    std::optional<Location>     m_doomed;           ///< The region that may be deleted, on the last page.
    std::optional<sf::Texture>  m_portrait;         ///< A picture of it.
    std::string                 m_trouble;          ///< Why one could not be deleted, or empty.
    std::string                 m_lastLevel;        ///< Of the location that was started last.
    Locations                   m_locations;
    std::shared_ptr<LocationBuilder> m_builder = std::make_shared<LocationBuilder>(m_locations);
    std::shared_ptr<LandmarkBuilder> m_landmarkBuilder = std::make_shared<LandmarkBuilder>();
    std::shared_ptr<LandmarkQueue>   m_landmarkQueue   = std::make_shared<LandmarkQueue>();
    std::shared_ptr<SharedLibrary>   m_library         = std::make_shared<SharedLibrary>();
    std::shared_ptr<Scene>      m_map;              ///< Where a new location is picked, once it has been open.
    sf::Texture                 m_menuBackground;   ///< Background texture displayed behind menu items.
    size_t                      m_selectedMenuIndex = 0;   ///< Index of the currently highlighted/selected menu item.
    std::optional<size_t>       m_hoveredMenuIndex;        ///< Index of the menu item currently under the mouse cursor, if any.
    std::optional<float>        m_hoverStartTime;   ///< Timestamp (in seconds) when mouse hover began on the current menu item.
    std::map<std::string, std::shared_ptr<Scene>> m_sceneMap; ///< Map binding menu string identifiers to target `Scene` instances.
    
    /** @brief Initializes menu choices, bindings, assets, and UI element positions. */
    void init();

    /** @brief Updates frame logic including cursor positioning and hover animations. */
    void update() override;

    /** @brief Lifecycle callback invoked when the scene terminates. */
    void onEnd() override;

    /** @brief Lifecycle callback invoked when entering the menu scene. */
    void onEnter() override;

    /** @brief Lifecycle callback invoked when exiting the menu scene. */
    void onExit() override;

    /**
     * @brief Processes user input actions (keyboard navigation, clicks, triggers).
     * @param action Input action event dispatched by the game engine.
     */
    void sDoAction(const Action& action) override;

    /**
     * @brief Performs point-in-bounds hit testing for mouse selection against menu items.
     * @param mousePosition Current 2D window coordinate of the mouse cursor in pixels.
     * @return Index of hit menu item if mouse overlaps an entry, otherwise `std::nullopt`.
     */
    std::optional<size_t> hitTestMenuIndex(const sf::Vector2i& mousePosition) const;

    /// @name The lists
    /// @{
    void showMain();
    void showLocations();
    void showLandmarks();            ///< Whose landmarks to look at.
    void showRegions();              ///< To delete one.
    void showSure(const Location& region);
    void goBack();                   ///< To the page before.
    void select(size_t index);
    void keepInSight();              ///< Scrolls to the selected item.
    size_t rowsShown() const;
    /// @}

    void startGame(const std::string& level);
    void openMap();
    void openCatalogue();
    void deleteRegion();
    bool isPlayedIn(const Location& location) const; ///< Whether the game that waits in the background is there.

    /** @brief Triggers execution or scene transition for the currently selected menu item. */
    void activateSelectedMenuItem();

public:

    /**
     * @brief Constructs `Scene_Menu` bound to the active game engine context.
     * @param gameEngine Reference to the primary `GameEngine` host.
     */
    Scene_Menu(GameEngine& gameEngine);

    /** @brief Renders background artwork, title text, and menu item options. */
    void sRender() override;

};