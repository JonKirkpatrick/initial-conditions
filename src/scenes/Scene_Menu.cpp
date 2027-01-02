#include <GL/glew.h>
#include "scenes/Scene_Menu.h"
#include "scenes/Scene_IC_Camp.h"
#include "scenes/Scene_Catalogue.h"
#include "scenes/Scene_Landmarks.h"
#include "scenes/Scene_NewLocation.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "core/Workshop.h"
#include "environment/RegionInfo.h"
#include "ecs/ComponentTypes.hpp"
#include "core/Action.hpp"
#include "core/InputBindings.h"
#include <SFML/Graphics.hpp>
#include "ui/Theme.h"
#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
           
namespace {

constexpr float FIRST_ROW = 325.f, ROW = 72.f; // Pixels

sf::String inFull(const std::string& words) { return sf::String::fromUtf8(words.begin(), words.end()); }

} // namespace

Scene_Menu::Scene_Menu(GameEngine& gameEngine)
    : Scene(gameEngine)
{
    init();
}

void Scene_Menu::init()
{
    registerAction(sf::Keyboard::Scancode::W,       InputAction::Up);
    registerAction(sf::Keyboard::Scancode::S,       InputAction::Down);
    registerAction(sf::Keyboard::Scancode::D,       InputAction::Play);
    registerAction(sf::Keyboard::Scancode::Up,      InputAction::Up);
    registerAction(sf::Keyboard::Scancode::Down,    InputAction::Down);
    registerAction(sf::Keyboard::Scancode::Enter,   InputAction::Play);
    registerAction(sf::Keyboard::Scancode::Escape,  InputAction::Quit);
    registerAction(sf::Mouse::Button::Left,         InputAction::LeftClick);
           
    registerAction(PadButton::PadUp,     InputAction::Up);
    registerAction(PadButton::PadDown,   InputAction::Down);
    registerAction(PadButton::StickUp,   InputAction::Up);
    registerAction(PadButton::StickDown, InputAction::Down);
    registerAction(PadButton::A,         InputAction::Play);
    registerAction(PadButton::Menu,      InputAction::Resume);
    registerAction(PadButton::B,         InputAction::Back);

    m_title = "NOM-NOM-CO";
    m_hasTools = Workshop::hasTools();
    showMain();

    m_menuBackground.loadFromFile("images/IC_Title.png");
    m_menuBackground.setSmooth(true);
}

void Scene_Menu::showMain()
{
    m_page = Page::Main;
    m_items = {
        { "New Game",       [this] { showLocations(); } },
        { "Resume Game",    [this] { m_game.changeScene("CAMP", nullptr, false, false); } },
    };
    if (m_hasTools)
    {
        m_items.push_back({ "Add a Location", [this] { openMap(); } });
        m_items.push_back({ "Landmarks",      [this] { showLandmarks(); } });
        m_items.push_back({ "Catalogue",      [this] { openCatalogue(); } });
        m_items.push_back({ "Make a Critter", [this] { startGame("critter_world.txt"); } });
    }
    m_items.push_back({ "Options", [this] { m_game.openOptions(); } });
    select(0);
}

void Scene_Menu::showLocations()
{
    m_page = Page::NewGame;
    m_locations.load();
    m_items.clear();
    for (const Location& location : m_locations.all())
        m_items.push_back({ location.title, [this, level = location.level] { startGame(level); } });
    if (m_hasTools && std::ranges::any_of(m_locations.all(), &Location::isRegion)) m_items.push_back({ "Delete a Location", [this] { showRegions(); } });
    m_items.push_back({ "Back", [this] { goBack(); } });

    // The one that was played last
    const auto last = std::ranges::find(m_locations.all(), m_lastLevel, &Location::level);
    select(last == m_locations.all().end() ? 0 : static_cast<size_t>(last - m_locations.all().begin()));
}

void Scene_Menu::showLandmarks()
{
    m_page = Page::Landmarks;
    m_locations.load();
    m_items.clear();
    for (const Location& location : m_locations.all())
        m_items.push_back({ location.title, [this, location] { m_game.changeScene("LANDMARKS", std::make_shared<Scene_Landmarks>(m_game, location, m_landmarkBuilder, m_landmarkQueue, m_library), false, true); } });
    m_items.push_back({ "Back", [this] { goBack(); } });
    select(0);
}

void Scene_Menu::showRegions()
{
    m_page = Page::Delete;
    m_items.clear();
    for (const Location& location : m_locations.all())
        if (location.isRegion()) m_items.push_back({ location.title, [this, location] { showSure(location); } });
    m_items.push_back({ "Back", [this] { goBack(); } });
    select(m_items.size() - 1); // So that nobody gets one by pressing twice
}

void Scene_Menu::showSure(const Location& region)
{
    m_page   = Page::Sure;
    m_doomed = region;
    m_trouble.clear();
    m_portrait.reset();
    try
    {
        const RegionPicture picture = RegionPicture::of(RegionFile(region.level));
        std::vector<std::uint8_t> pixels;
        for (size_t i = 0; i < picture.pixels.size(); i += 3) pixels.insert(pixels.end(), { picture.pixels[i], picture.pixels[i + 1], picture.pixels[i + 2], 255 });
        if (!pixels.empty()) m_portrait.emplace(sf::Image(sf::Vector2u(picture.width, picture.height), pixels.data()));
    }
    catch (const std::exception& error) { std::cerr << error.what() << std::endl; }

    m_items = {
        { "Keep It",   [this] { goBack(); } },
        { "Delete It", [this] { deleteRegion(); } },
    };
    select(0);
}

void Scene_Menu::goBack()
{
    if (m_page == Page::Sure) showRegions();
    else if (m_page == Page::Delete) showLocations();
    else showMain();
}

bool Scene_Menu::isPlayedIn(const Location& location) const
{
    const auto camp = std::dynamic_pointer_cast<Scene_IC_Camp>(m_game.scene("CAMP"));
    return camp && camp->levelPath() == location.level;
}

void Scene_Menu::deleteRegion()
{
    try
    {
        const bool isPlayed = isPlayedIn(*m_doomed);
        m_locations.remove(*m_doomed);
        if (isPlayed) m_game.endScene("CAMP");
    }
    catch (const std::exception& error)
    {
        m_trouble = error.what();
        return;
    }
    if (std::ranges::any_of(m_locations.all(), &Location::isRegion)) showRegions();
    else showLocations();
}

void Scene_Menu::startGame(const std::string& level)
{
    if (m_page == Page::NewGame) m_lastLevel = level;
    // Replace any game already in progress, otherwise the new scene is discarded
    m_game.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(m_game, level), false, true);
}

void Scene_Menu::openMap()
{
    // Only once: afterwards it is still where the player left it
    if (!m_map) m_map = std::make_shared<Scene_NewLocation>(m_game, m_builder);
    m_game.changeScene("NEW_LOCATION", m_map);
}

void Scene_Menu::openCatalogue()
{
    m_locations.load();
    m_game.changeScene("CATALOGUE", std::make_shared<Scene_Catalogue>(m_game, m_library, m_locations.all()), false, true);
}

void Scene_Menu::select(size_t index)
{
    m_selectedMenuIndex = index;
    m_hoveredMenuIndex.reset();
    m_hoverStartTime.reset();
    m_firstShown = 0;
    keepInSight();
}

size_t Scene_Menu::rowsShown() const
{
    constexpr float BELOW = 90.f; // Pixels kept free at the bottom
    const float room = static_cast<float>(m_game.window().getSize().y) - FIRST_ROW - BELOW;
    return std::max<size_t>(static_cast<size_t>(std::max(room / ROW, 0.f)), 3);
}

void Scene_Menu::keepInSight()
{
    const size_t shown = rowsShown();
    if (m_selectedMenuIndex < m_firstShown) m_firstShown = m_selectedMenuIndex;
    if (m_selectedMenuIndex >= m_firstShown + shown) m_firstShown = m_selectedMenuIndex + 1 - shown;
}

std::optional<size_t> Scene_Menu::hitTestMenuIndex(const sf::Vector2i& mousePosition) const
{
    sf::Vector2f mappedMouse = m_game.window().mapPixelToCoords(
        sf::Vector2i(mousePosition.x, mousePosition.y)
    );

    sf::Text menuText(Assets::Instance().getFont("Good"));
    menuText.setCharacterSize(48);

    for (size_t i = m_firstShown; i < std::min(m_items.size(), m_firstShown + rowsShown()); i++)
    {
        menuText.setString(inFull(m_items[i].label));
        float textWidth = menuText.getGlobalBounds().size.x;
        float textHeight = menuText.getGlobalBounds().size.y;
        float x = m_game.window().getSize().x / 2.f - textWidth / 2.f;
        float y = FIRST_ROW + (i - m_firstShown) * ROW + 16.f;

        sf::FloatRect hitRect({x, y}, {textWidth, textHeight});
        if (hitRect.contains(mappedMouse))
        {
            return i;
        }
    }

    return std::nullopt;
}

void Scene_Menu::activateSelectedMenuItem()
{
    const auto pick = m_items[m_selectedMenuIndex].pick; // It may change the list
    pick();
}

void Scene_Menu::onExit()
{
    AudioManager::Instance().music.stopAll();
}

void Scene_Menu::onEnter()
{
    auto& track = Assets::Instance().getMusic("MusicTitle");
    AudioManager::Instance().music.playExclusive(track);
    showMain();
}
           
void Scene_Menu::update()
{
    m_entityManager.update();

    m_landmarkBuilder->update();
    m_landmarkQueue->update();
    m_library->update();

    // A location that is made meanwhile joins the list as soon as it is there
    const bool wasBusy = m_builder->isBusy();
    m_builder->update();
    if (wasBusy && !m_builder->isBusy() && m_page == Page::NewGame)
    {
        const size_t selected = m_selectedMenuIndex;
        showLocations();
        select(std::min(selected, m_items.size() - 1));
    }
}

void Scene_Menu::sDoAction(const Action& action)
{
    const size_t numItems = m_items.size();

    if (action.type() == "START")
    {
        if (action.name() == InputAction::Up)
        {
            m_selectedMenuIndex = (m_selectedMenuIndex + numItems - 1) % numItems;
            keepInSight();
        }
        else if (action.name() == InputAction::Down)
        {
            m_selectedMenuIndex = (m_selectedMenuIndex + 1) % numItems;
            keepInSight();
        }
        else if (action.name() == InputAction::Play)
        {
            activateSelectedMenuItem();
        }
        else if (action.name() == InputAction::Resume)
        {
            m_game.changeScene("CAMP", nullptr, false, false);
        }
        else if (action.name() == InputAction::Quit)
        {
            if (m_page != Page::Main) goBack();
            else onEnd();
        }
        else if (action.name() == InputAction::Back)
        {
            if (m_page != Page::Main) goBack();
        }
        else if (action.name() == InputAction::MouseWheelScroll)
        {
            const size_t last = numItems - std::min(numItems, rowsShown());
            if (action.scrollDelta() > 0.f && m_firstShown > 0) m_firstShown--;
            if (action.scrollDelta() < 0.f && m_firstShown < last) m_firstShown++;
        }
        else if (action.name() == InputAction::LeftClick)
        {
            if (const auto hoveredIndex = hitTestMenuIndex(action.pos()))
            {
                m_selectedMenuIndex = *hoveredIndex;
                activateSelectedMenuItem();
            }
        }
        else if (action.name() == InputAction::MouseMove)
        {
            auto prevHovered = m_hoveredMenuIndex;
            m_hoveredMenuIndex = hitTestMenuIndex(action.pos());
            if (m_hoveredMenuIndex)
            {
                m_selectedMenuIndex = *m_hoveredMenuIndex;
                // If the hovered menu item changed, reset the hover start time
                if (!prevHovered || *prevHovered != *m_hoveredMenuIndex)
                {
                    m_hoverStartTime = m_game.getElapsedClock().getElapsedTime().asSeconds();
                }
            }
            else
            {
                m_hoverStartTime = std::nullopt;
            }
        }
    }
}

void Scene_Menu::sRender()
{
    const sf::Color& background = Theme::color(Theme::ColorRole::BackgroundBase);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(background.r / 255.f, background.g / 255.f, background.b / 255.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Renderer2D& renderer = m_game.renderer2D();
    renderer.begin(m_game.window().getSize());

    sf::Sprite backgroundSprite(m_menuBackground);
    backgroundSprite.setPosition({0, 0});
    sf::Vector2f scale(
        static_cast<float>(m_game.window().getSize().x) / static_cast<float>(m_menuBackground.getSize().x),
        static_cast<float>(m_game.window().getSize().y) / static_cast<float>(m_menuBackground.getSize().y)
    );
    backgroundSprite.setScale(scale);

    renderer.draw(backgroundSprite);

    // On the page that asks whether to delete a region, the words are smaller and have to be read
    constexpr float ASKING = FIRST_ROW - 42.f, MARGIN = 14.f, LINE = 42.f;
    const bool  isSure   = m_page == Page::Sure && m_doomed;
    const float portrait = isSure && m_portrait ? m_portrait->getSize().y + 16.f : 0.f;
    if (isSure)
    {
        const sf::Vector2f size(860.f, FIRST_ROW - ASKING + m_items.size() * ROW + 16.f + portrait + 2.f * LINE + 2.f * MARGIN);
        sf::RectangleShape panel(size);
        panel.setPosition({ std::round((m_game.window().getSize().x - size.x) / 2.f), ASKING - MARGIN });
        panel.setFillColor(sf::Color(20, 24, 32, 215));
        renderer.draw(panel);
    }

    sf::Text menuText(Assets::Instance().getFont("Good"));
    sf::Text menuTextShadow(Assets::Instance().getFont("Good"));
    menuText.setCharacterSize(76);
    menuTextShadow.setCharacterSize(76);
    menuTextShadow.setFillColor(Theme::color("shadow"));

    menuText.setString(m_title);
    menuText.setFillColor(Theme::color("major-title"));
    sf::Vector2f titlePosition(m_game.window().getSize().x / 2 - menuText.getGlobalBounds().size.x / 2, 184);
    menuTextShadow.setString(m_title);
    menuTextShadow.setPosition(titlePosition + sf::Vector2f(3, 3)); // slight offset for shadow effect
    renderer.draw(menuTextShadow);
    menuText.setPosition(titlePosition);
    renderer.draw(menuText);

    const sf::Color& normalColor = Theme::color("normal");
    const sf::Color& selectedColor = Theme::color("active");

    // draw all of the menu options
    menuText.setCharacterSize(48);
    menuTextShadow.setCharacterSize(48);

    const float elapsedSeconds = m_game.getElapsedClock().getElapsedTime().asSeconds();
    const size_t shownEnd = std::min(m_items.size(), m_firstShown + rowsShown());
    for (size_t i = m_firstShown; i < shownEnd; i++)
    {
        bool isSelected = (i == m_selectedMenuIndex);
        bool isHovered = m_hoveredMenuIndex.has_value() && i == *m_hoveredMenuIndex;
        const sf::Color finalColor = isSelected ? selectedColor : normalColor;

        menuText.setString(inFull(m_items[i].label));
        menuText.setScale({ 1.0f, 1.0f });
        menuTextShadow.setScale({ 1.0f, 1.0f });

        float hoverPulseY = 0.0f;
        float height = 0.0f;
        if (isHovered)
        {
            float hoverAnimTime = 0.0f;
            if (m_hoverStartTime)
            {
                hoverAnimTime = elapsedSeconds - *m_hoverStartTime;
                if (hoverAnimTime < 0.0f) hoverAnimTime = 0.0f; // safety
            }
            // Use hoverAnimTime instead of global elapsedSeconds for the pulse
            const float pulse = std::sin(hoverAnimTime * 7.5f);
            height = std::pow((pulse + 1.0f) * 0.5f, 1.5f);
            const float scale = 1.0f + (height * 0.03f);
            const float shadowScale = 1.0f + (height * 0.05f);
            menuText.setScale({ scale, scale });
            menuTextShadow.setScale({ shadowScale, shadowScale });
            hoverPulseY = -3.0f * height;
        }

        sf::Vector2f itemPosition(
            m_game.window().getSize().x / 2 - menuText.getGlobalBounds().size.x / 2,
            FIRST_ROW + (i - m_firstShown) * ROW + hoverPulseY
        );
        
        menuText.setFillColor(finalColor);
        
        menuTextShadow.setString(inFull(m_items[i].label));
        const sf::Vector2f baseShadowOffset = sf::Vector2f(3, 3);
        const sf::Vector2f shadowOffset = baseShadowOffset + sf::Vector2f(3.0f, 3.0f) * height;
        float alphaFactor = 1.0f - (height * height * 0.3f);
        sf::Color shadowColor = Theme::color("shadow");
        shadowColor.a = static_cast<uint8_t>(shadowColor.a * alphaFactor);
        menuTextShadow.setLetterSpacing(1.0f - (height * 0.125f));
        menuTextShadow.setFillColor(shadowColor);
        menuTextShadow.setPosition(itemPosition + shadowOffset);
        renderer.draw(menuTextShadow);
        menuText.setPosition(itemPosition);
        renderer.draw(menuText);
    }

    // Reset transform and style state before drawing footer text.
    menuText.setScale({ 1.0f, 1.0f });
    menuTextShadow.setScale({ 1.0f, 1.0f });
    menuTextShadow.setFillColor(Theme::color("shadow"));
    menuTextShadow.setLetterSpacing(1.0f);

    // Smaller lines: that a list goes on, and how a new location is coming along
    const auto note = [&](const std::string& words, float y, unsigned int size = 24)
    {
        menuText.setCharacterSize(size);
        menuTextShadow.setCharacterSize(size);
        menuText.setString(inFull(words));
        menuTextShadow.setString(inFull(words));
        const sf::Vector2f place(std::round(m_game.window().getSize().x / 2.f - menuText.getGlobalBounds().size.x / 2.f), y);
        menuTextShadow.setPosition(place + sf::Vector2f(2, 2));
        renderer.draw(menuTextShadow);
        menuText.setFillColor(normalColor);
        menuText.setPosition(place);
        renderer.draw(menuText);
    };
    if (m_firstShown > 0) note("...", FIRST_ROW - 24.f);
    if (shownEnd < m_items.size()) note("...", FIRST_ROW + (shownEnd - m_firstShown) * ROW - 8.f);
    if (m_page == Page::Delete) note("Which one should go?", FIRST_ROW - 48.f, 28);
    if (m_page == Page::Landmarks) note("Landmarks of which location?", FIRST_ROW - 48.f, 28);
    if (isSure)
    {
        constexpr double SIDE = Region::TILE / 1000.0; // Kilometres
        note(std::format("Delete {}?", m_doomed->title), ASKING, 32);
        float y = FIRST_ROW + m_items.size() * ROW + 16.f;
        if (m_portrait)
        {
            sf::Sprite land(*m_portrait);
            land.setPosition({ std::round((m_game.window().getSize().x - m_portrait->getSize().x) / 2.f), y });
            renderer.draw(land);
        }
        y += portrait;
        note(std::format("{:.0f} by {:.0f} km, {:.0f} MB. It can't be brought back.", m_doomed->cols * SIDE, m_doomed->rows * SIDE, std::ceil(m_doomed->bytes / 1e6)), y, 28);
        if (!m_trouble.empty()) note(m_trouble, y + LINE);
        else if (isPlayedIn(*m_doomed)) note("Your game in progress is there, and ends too.", y + LINE, 28);
    }
    const float bottom = m_game.window().getSize().y - 48.f;
    const std::string& finished = m_builder->finished();
    if (m_builder->isBusy()) note("Building " + m_builder->region().title + "  " + m_builder->took(), bottom);
    else if (!finished.empty() && m_locations.isTaken(finished)) note(m_builder->region().title + " is ready", bottom);
    else if (finished.empty() && !m_builder->trouble().empty()) note("The last location was not built. See Add a Location", bottom);

    const LandmarkBuilder& landmark = *m_landmarkBuilder;
    const LandmarkQueue& queue = *m_landmarkQueue;
    if (queue.isWorking())
    {
        const std::string what = queue.isMaking() ? "Making landmarks of " : "Checking photos of ";
        note(queue.paused().empty() ? std::format("{}{}  {} of {}  {}", what, queue.regionName(), queue.number(), queue.of(), queue.took()) : "The landmarks wait for your agent. See Landmarks", bottom - 32.f);
    }
    else if (landmark.isBusy()) note("Making " + landmark.name() + "  " + landmark.took(), bottom - 32.f);
    else if (landmark.isKept()) note(landmark.name() + " is made", bottom - 32.f);
    else if (!landmark.trouble().empty() || !landmark.missing().empty()) note("The last landmark was not made. See Landmarks", bottom - 32.f);

    renderer.end();
}

void Scene_Menu::onEnd()
{
    m_game.quit();
}