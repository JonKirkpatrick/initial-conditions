/**
 * @file Scene_Landmarks.h
 * @brief A map of one region with its landmarks: which there are, where they are, and which of them have a model.
 */

#pragma once

#include "environment/Landmarks.h"
#include "environment/Locations.h"
#include "environment/RoadRibbon.h"
#include "renderer/RegionMap.h"
#include "scenes/LandmarkBuilder.h"
#include "scenes/LandmarkQueue.h"
#include "scenes/Scene.h"
#include "scenes/SharedLibrary.h"
#include "scenes/ShareForm.h"

#include <SFML/Graphics.hpp>
#include <atomic>
#include <cstddef>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Drag the map, zoom in, and click a landmark, or pick it from the list, to read about it and to have it made.
 *
 * A second page of the panel is for making many: which have good photos, which of those to make, and what that would use.
 *
 * The land is painted in the background. Until then the small picture in the region's file stands in for it.
 */
class Scene_Landmarks : public Scene
{
public:
    /** @param builder,queue,library Shared with the menu, as they go on when this is gone. */
    Scene_Landmarks(GameEngine& game, const Location& location, std::shared_ptr<LandmarkBuilder> builder, std::shared_ptr<LandmarkQueue> queue,
                    std::shared_ptr<SharedLibrary> library);
    ~Scene_Landmarks() override;

    void update() override;
    void sRender() override;
    void sDoAction(const Action& action) override;
    void sPad(const PadState& pad) override { m_pad = pad; }
    bool isTyping() const override;
    void onEnter() override;
    void onExit() override;

private:
    /// What is made in the background.
    struct Painted
    {
        LandPicture             land;
        std::vector<RibbonLine> roads;
    };

    void onEnd() override {}
    void load(const Location& location);
    bool isMade(const Landmark& landmark) const { return m_models.contains(landmark.id) || m_made.contains(landmark.id); }
    sf::Color colourOf(const Landmark& landmark) const;

    /// @name The map
    /// @{
    glm::dvec2 mapSize() const; ///< In pixels, beside the panel.
    float panelWidth() const;
    void movePad(float dt);
    void drawShapes(Renderer2D& renderer);
    void drawPins(Renderer2D& renderer);
    void drawScale(Renderer2D& renderer);
    std::optional<std::size_t> landmarkAt(glm::dvec2 pixel) const;
    /// @}

    /// @name The list
    /// @{
    void filter();                                 ///< Lists those that have the letters in their names.
    void select(std::size_t index, bool isShown);  ///< @param isShown Whether the map goes there.
    void step(int by);                             ///< To another one in the list.
    void drawPanel();
    void drawList(float height);
    void drawFacts();
    void drawMaking(const Landmark& landmark); ///< The button, or how it is coming along.
    void drawPicture(const Landmark& landmark);
    /// @}

    /// @name Making many
    /// @{
    void turnPage();                               ///< Between one at a time and many.
    const LandmarkQueue::Known* known(const Landmark& landmark) const; ///< Nothing if it is made, or nobody knows yet.
    std::vector<std::string> ticked() const;       ///< Ids of those to make, the most important first.
    void toggle(std::size_t index);                ///< Whether that one is to be made.
    void goOn();                                   ///< What the button does: looks for photos, asks whether one is sure, or makes them.
    void drawVerdict(const Landmark& landmark);
    void drawMany();
    void drawWork();                               ///< How it is coming along.
    /// @}

    /// @name Those that others have shared
    /// @{
    const SharedAsset* shared(const Landmark& landmark) const; ///< One to have instead of making it. Null if there is none, or it is made.
    void drawShared(const Landmark& landmark, const SharedAsset& asset);
    void share(const Landmark& landmark);          ///< The player's own, with everyone.
    void takeAll();                                ///< Every one that is shared and not made yet.
    /// @}

    /// @name Making them
    /// @{
    bool canMake(const Landmark& landmark) const;
    void make();                                   ///< The selected one.
    void lookAtShelf();                            ///< Which have been made.
    /// @}

    std::shared_ptr<LandmarkBuilder> m_builder;
    std::shared_ptr<LandmarkQueue>   m_queue;
    std::shared_ptr<SharedLibrary>   m_library;
    ShareForm                        m_form;           ///< Takes the place of the list while it is open.
    bool                             m_isMany = false; ///< Which page it is.
    bool                             m_isSure = false; ///< It asks whether one is sure.
    int                              m_most = 5;       ///< How many to make.
    std::map<std::string, std::filesystem::path> m_made; ///< By the player's agent: ids and folders.
    std::optional<sf::Texture> m_picture;    ///< Of the model of one landmark.
    std::string                m_pictured;   ///< Which one, or empty.
    bool                       m_hasBefore = false; ///< Whether there is an earlier model of that one.

    std::string              m_region;       ///< Its file.
    std::string              m_title;
    std::string              m_missing;  ///< Why there is no map, or empty.
    std::vector<std::string> m_credits;
    std::vector<Landmark>    m_landmarks;
    std::map<std::string, std::string> m_models; ///< Of the game, by the id of the landmark.
    RegionMap                m_map;
    RegionView               m_view;
    bool                     m_isNew = true;     ///< The view has not been set yet.

    std::atomic<bool>        m_isStopped = false;
    std::atomic<float>       m_done = 0.0f;
    std::future<Painted>     m_painting;

    std::optional<std::size_t> m_selected, m_hovered; ///< Among the landmarks.
    std::vector<std::size_t>   m_listed;
    std::string                m_search;
    bool                       m_isToScroll = false;  ///< The list has to show the selected one.

    bool       m_isPressed = false, m_isDragged = false;
    glm::dvec2 m_pressedAt{ 0.0 }, m_dragFrom{ 0.0 }, m_mouse{ 0.0 };
    PadState   m_pad;
    float      m_lastTime = 0.0f;
    std::function<void()> m_next; ///< To another scene, once this frame has been drawn.
};
