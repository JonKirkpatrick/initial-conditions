/**
 * @file Scene_Catalogue.h
 * @brief The landmarks in the assets repository: finding one, looking at it from all sides, and getting it.
 */

#pragma once

#include "environment/Landmarks.h"
#include "environment/Locations.h"
#include "renderer/ModelPreview.h"
#include "scenes/Scene.h"
#include "scenes/SharedLibrary.h"

#include <SFML/Graphics.hpp>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

/**
 * @brief Pictures of all of them on the left, and a panel on the right that searches them and tells about the selected one.
 *
 * A second click on a picture, or the button, shows the model itself in place of the pictures.
 */
class Scene_Catalogue : public Scene
{
public:
    /** @param library Shared with the menu. @param locations Where the player can go, to say where each one would stand. */
    Scene_Catalogue(GameEngine& game, std::shared_ptr<SharedLibrary> library, const std::vector<Location>& locations);

    void update() override;
    void sRender() override;
    void sDoAction(const Action& action) override;
    void sPad(const PadState& pad) override { m_pad = pad; }
    bool isTyping() const override;
    void onEnter() override;
    void onExit() override;

private:
    /// Where one of them would stand.
    struct Home
    {
        std::set<std::string>    ids;    ///< Of the landmarks in the player's regions that it is.
        std::vector<std::string> places; ///< Titles of those regions.
    };
    enum class State { Away, Here, Older, Own, OfTheGame }; ///< Whether it is among the player's landmarks, and which.

    void onEnd() override {}
    void look();                                   ///< Again, after something has changed.
    void filter();
    const SharedAsset* selected() const;           ///< May be null.
    void select(std::size_t index);                ///< A place in the list of what was found.
    void step(int by);
    State stateOf(const SharedAsset& asset) const;
    std::set<std::string> idsOf(const SharedAsset& asset) const; ///< What it would be on the shelf.

    void see();                                    ///< The model of the selected one.
    void keep();                                   ///< Puts the selected one among the player's landmarks.
    void goBack();

    float panelWidth() const;
    void drawPanel();
    void drawFacts(const SharedAsset& asset);
    void drawPictures();
    sf::Texture* pictureOf(const SharedAsset& asset);

    std::shared_ptr<SharedLibrary> m_library;
    std::vector<std::pair<std::string, std::vector<Landmark>>> m_regions; ///< Titles, and what is there.
    std::map<std::string, std::string> m_ofTheGame; ///< Landmarks that the game has models of.
    std::map<std::string, Home>  m_homes;           ///< By the id of the asset.
    std::map<std::string, State> m_states;
    std::map<std::string, std::unique_ptr<sf::Texture>> m_textures; ///< Null if there is no picture.

    std::vector<std::size_t> m_found;    ///< In the catalogue.
    std::string              m_search, m_tag;
    bool                     m_isOnlyMine = false; ///< Only those that would stand in the player's regions.
    std::string              m_selected; ///< Its id, or empty.
    bool                     m_isToScroll = false;
    int                      m_columns = 1;

    ModelPreview       m_preview;
    ModelPreview::View m_view;
    bool               m_isSeeing = false;  ///< The model takes the place of the pictures.
    std::string        m_seen;              ///< The folder that the model is from, or empty.
    bool               m_isTurning = true;  ///< By itself, until the player turns it.
    bool               m_isPressed = false;
    glm::vec2          m_mouse{ 0.0f };
    PadState           m_pad;
    float              m_lastTime = 0.0f;
    std::function<void()> m_next; ///< To another scene, once this frame has been drawn.
};
