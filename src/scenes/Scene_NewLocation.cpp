#include <GL/glew.h>
#include "scenes/Scene_NewLocation.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "scenes/Scene_IC_Camp.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_stdlib.h"
#include "ui/PanelStyle.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace {

const sf::Color SEA(190, 214, 224), LAND(236, 231, 216), INK(29, 43, 54), REGION(184, 67, 31), MADE(46, 110, 72);

constexpr double KM = Region::TILE / 1000.0;
constexpr double MB_PER_TILE = 0.08; // On land. Tiles of the open sea have less

sf::Vector2f toSfml(glm::dvec2 v) { return sf::Vector2f(sf::Vector2<double>(v.x, v.y)); }

std::string coordinates(glm::dvec2 place)
{
    return std::format("{:.3f}° {}   {:.3f}° {}", std::abs(place.x), place.x < 0 ? "S" : "N", std::abs(place.y), place.y < 0 ? "W" : "E");
}

} // namespace

Scene_NewLocation::Scene_NewLocation(GameEngine& game, std::shared_ptr<LocationBuilder> builder)
    : Scene(game)
    , m_builder(std::move(builder))
{
    registerAction(sf::Mouse::Button::Left, InputAction::LeftClick);
    registerAction(sf::Keyboard::Scancode::Escape, InputAction::Quit);
    registerAction(PadButton::Menu, InputAction::Quit);
    registerAction(PadButton::B, InputAction::Quit);
    registerAction(PadButton::A, InputAction::Play);
    registerAction(PadButton::X, InputAction::Action);
    registerAction(PadButton::PadUp, InputAction::Up);
    registerAction(PadButton::PadDown, InputAction::Down);
    registerAction(PadButton::PadLeft, InputAction::MoveLeft);
    registerAction(PadButton::PadRight, InputAction::MoveRight);

    if (!m_world.load(m_builder->worldMap())) m_missing = "The map of the world can't be read: " + m_builder->worldMap().string();
    m_view.size  = mapSize();
    m_view.unit  = static_cast<double>(height()) / 1080.0;
    m_view.scale = 0.0; // As much of the world as fits
    m_view.keepInside();
}

void Scene_NewLocation::onEnter()
{
    AudioManager::Instance().music.playExclusive(Assets::Instance().getMusic("MusicTitle"));
    m_builder->landfall().look();
    m_lastTime = 0.0f;
    m_drag     = Drag::None;
}

void Scene_NewLocation::onExit()
{
    AudioManager::Instance().music.stopAll();
    m_drag = Drag::None;
    m_pad  = {};
}

bool Scene_NewLocation::isTyping() const { return ImGui::GetIO().WantTextInput; }

void Scene_NewLocation::update()
{
    const float now = m_game.getElapsedClock().getElapsedTime().asSeconds();
    const float dt  = m_lastTime > 0.0f ? std::min(now - m_lastTime, 0.1f) : 0.0f;
    m_lastTime = now;

    if (m_next)
    {
        const auto next = std::exchange(m_next, {});
        next(); // This scene may be gone afterwards
        return;
    }
    const bool wasBusy = m_builder->isBusy();
    m_builder->update();
    if (wasBusy && !m_builder->finished().empty()) m_region.reset(), m_isNamed = false;

    m_view.size = mapSize();
    movePad(dt);
    m_view.keepInside();
    drawPanel();
}

// -------------------------------------------------------------------------
// What the player does
// -------------------------------------------------------------------------

void Scene_NewLocation::sDoAction(const Action& action)
{
    if (action.name() == InputAction::LeftClick && action.type() == "END")
    {
        if (m_drag == Drag::Drawing) m_isDrawing = false;
        m_drag = Drag::None;
    }
    if (action.type() != "START") return;

    const auto grow = [&](int cols, int rows)
    {
        if (!m_region) return;
        m_region->cols = std::clamp(m_region->cols + cols, Region::SMALLEST, Region::LARGEST);
        m_region->rows = std::clamp(m_region->rows + rows, Region::SMALLEST, Region::LARGEST);
        changed();
    };
    if (action.name() == InputAction::Quit)
    {
        // One step back at a time
        if (m_isDrawing) m_isDrawing = false, m_drag = Drag::None;
        else m_game.changeScene("MENU", nullptr, false, false);
    }
    else if (action.name() == InputAction::LeftClick)        press({ action.pos().x, action.pos().y });
    else if (action.name() == InputAction::MouseMove)        point({ action.pos().x, action.pos().y });
    else if (action.name() == InputAction::MouseWheelScroll) m_view.zoom(std::exp(action.scrollDelta() * 0.22), m_mouse);
    else if (action.name() == InputAction::Play)             placeInMiddle();
    else if (action.name() == InputAction::Action)           build();
    else if (action.name() == InputAction::Up)               grow(0, 1);
    else if (action.name() == InputAction::Down)             grow(0, -1);
    else if (action.name() == InputAction::MoveRight)        grow(1, 0);
    else if (action.name() == InputAction::MoveLeft)         grow(-1, 0);
}

void Scene_NewLocation::movePad(float dt)
{
    constexpr double SPEED = 0.9, ZOOM = 1.8; // Heights of the screen per second, and how quickly it zooms
    const glm::dvec2 way = glm::dvec2(m_pad.left.x, m_pad.left.y) * SPEED * m_view.size.y * double(dt);
    if (way != glm::dvec2(0.0)) m_view.middle = m_view.toMap(m_view.size / 2.0 + way);
    if (m_pad.gas != m_pad.brake) m_view.zoom(std::exp((m_pad.gas - m_pad.brake) * ZOOM * dt), m_view.size / 2.0);
}

void Scene_NewLocation::press(glm::dvec2 pixel)
{
    m_mouse = pixel;
    if (!m_missing.empty() || pixel.x >= m_view.size.x) return;
    const glm::dvec2 place = m_view.toMap(pixel);
    if (m_isDrawing || ImGui::GetIO().KeyShift) m_drag = Drag::Drawing, m_dragFrom = place;
    else if (isInRegion(place))                 m_drag = Drag::Region, m_dragFrom = place, m_regionFrom = { m_region->north, m_region->west };
    else                                        m_drag = Drag::Map, m_dragFrom = pixel;
}

void Scene_NewLocation::point(glm::dvec2 pixel)
{
    m_mouse = pixel;
    const glm::dvec2 place = m_view.toMap(pixel);
    if (m_drag == Drag::Drawing) choose(m_dragFrom, place);
    else if (m_drag == Drag::Region)
    {
        m_region->north = m_regionFrom.x + place.x - m_dragFrom.x;
        m_region->west  = m_regionFrom.y + place.y - m_dragFrom.y;
        changed();
    }
    else if (m_drag == Drag::Map)
    {
        m_view.middle += m_view.toMap(m_dragFrom) - place;
        m_view.keepInside();
        m_dragFrom = pixel;
    }
}

bool Scene_NewLocation::isInRegion(glm::dvec2 place) const
{
    if (!m_region) return false;
    const auto [north, west, south, east] = m_region->outline();
    return place.x < north && place.x > south && place.y > west && place.y < east;
}

void Scene_NewLocation::choose(glm::dvec2 from, glm::dvec2 to)
{
    const auto tiles = [](double metres) { return std::clamp(static_cast<int>(std::lround(std::min(metres / Region::TILE, 1000.0))), Region::SMALLEST, Region::LARGEST); };
    const glm::dvec2 metres = Region::metresPerDegree((from.x + to.x) / 2.0);
    if (!m_region) m_region.emplace();
    m_region->north = std::max(from.x, to.x);
    m_region->west  = std::min(from.y, to.y);
    m_region->rows  = tiles(std::abs(from.x - to.x) * metres.x);
    m_region->cols  = tiles(std::abs(from.y - to.y) * metres.y);
    const auto [north, west, south, east] = m_region->outline();
    if (from.x < to.x) m_region->north = from.x + north - south;
    if (from.y > to.y) m_region->west  = from.y - east + west;
    changed();
}

void Scene_NewLocation::placeInMiddle()
{
    if (!m_missing.empty()) return;
    constexpr int ORDINARY = 20; // Tiles
    if (!m_region) m_region = Region{ .rows = ORDINARY, .cols = ORDINARY };
    m_region->north = m_view.middle.x;
    m_region->west  = m_view.middle.y;
    const auto [north, west, south, east] = m_region->outline();
    m_region->north += (north - south) / 2.0;
    m_region->west  -= (east - west) / 2.0;
    changed();
}

void Scene_NewLocation::changed()
{
    if (m_isNamed) return;
    const auto [north, west, south, east] = m_region->outline();
    constexpr double NEARBY = 60.0; // Kilometres
    const WorldMap::Town* town = m_world.nearestTown({ (north + south) / 2.0, (west + east) / 2.0 }, NEARBY);
    m_region->title = town != nullptr ? town->name : "";
}

void Scene_NewLocation::build()
{
    if (!m_region || m_builder->isBusy() || !m_missing.empty() || !m_builder->landfall().isReady()) return;
    m_region->name = Locations::nameFor(m_region->title);
    m_builder->start(*m_region);
}

// -------------------------------------------------------------------------
// The panel
// -------------------------------------------------------------------------

float Scene_NewLocation::panelWidth() const { return std::round(std::min(m_game.readingFont()->FontSize * 23.0f, static_cast<float>(width()) * 0.42f)); }

glm::dvec2 Scene_NewLocation::mapSize() const { return { static_cast<double>(width()) - panelWidth(), static_cast<double>(height()) }; }

void Scene_NewLocation::drawPanel()
{
    ImFont* font = m_game.readingFont();
    const PanelStyle style(font, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::SetNextWindowPos({ static_cast<float>(width()) - panelWidth(), 0.0f });
    ImGui::SetNextWindowSize({ panelWidth(), static_cast<float>(height()) });
    ImGui::Begin("##NewLocation", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse
                                               | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
    ImGui::PushTextWrapPos(0.0f);
    const ImVec4 highlight = PanelStyle::toImGui(Theme::color("major-title"));
    ImGui::TextColored(highlight, "Add a location");
    if (!m_missing.empty()) ImGui::TextUnformatted(m_missing.c_str());
    else
    {
        drawLandfall();
        drawSearch();
        ImGui::Spacing();
        drawChoice();
    }
    drawWork();
    ImGui::Spacing();
    if (ImGui::Button("Back to the menu")) m_next = [this] { m_game.changeScene("MENU", nullptr, false, false); };

    ImGui::Spacing();
    ImGui::SetWindowFontScale(0.62f);
    LandfallApp& landfall = m_builder->landfall();
    if (landfall.isReady())
    {
        ImGui::TextDisabled("Landfall %s", landfall.version().c_str());
        if (landfall.isOwn() && !m_builder->isBusy())
        {
            ImGui::SameLine();
            if (ImGui::SmallButton("Get the newest")) landfall.fetch();
        }
    }
    ImGui::TextDisabled("%s", "Map: Natural Earth. Height: produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018, "
                              "provided under COPERNICUS by the European Union and ESA; all rights reserved. Depth of the sea: NOAA. "
                              "Roads, water and what covers the land: © OpenStreetMap contributors, under the Open Database License.");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleVar();
}

void Scene_NewLocation::drawLandfall()
{
    LandfallApp& landfall = m_builder->landfall();
    const ImVec4 highlight = PanelStyle::toImGui(Theme::color("major-title"));
    switch (landfall.state())
    {
    case LandfallApp::State::Unknown:
    case LandfallApp::State::Ready:
        if (landfall.trouble().empty()) return; // A newer one could not be had
        ImGui::TextUnformatted(landfall.trouble().c_str());
        break;
    case LandfallApp::State::Looking:
        ImGui::TextDisabled("Looking for Landfall");
        break;
    case LandfallApp::State::Missing:
        if (!landfall.trouble().empty()) ImGui::TextUnformatted(landfall.trouble().c_str());
        if (!LandfallApp::canFetch())
        {
            ImGui::TextUnformatted("Landfall makes the land, and there is none ready for this kind of computer. See github.com/JonKirkpatrick/landfall-app.");
            break;
        }
        ImGui::TextUnformatted("The land is made by Landfall, a free program of its own. The game can download it from GitHub: about 100 MB, and 400 MB once it is unpacked.");
        if (ImGui::Button("Get Landfall", { -1.0f, 0.0f })) landfall.fetch();
        break;
    case LandfallApp::State::Fetching:
        ImGui::TextColored(highlight, "Getting Landfall");
        ImGui::SameLine();
        ImGui::TextDisabled("%s", landfall.progress().c_str());
        ImGui::TextDisabled("%s", "You can pick a region meanwhile.");
        if (ImGui::Button("Stop##Landfall")) landfall.stop();
        break;
    }
    ImGui::Separator();
}

void Scene_NewLocation::drawSearch()
{
    ImGui::SetNextItemWidth(-1.0f);
    const bool isSent = ImGui::InputTextWithHint("##Search", "Go to a town", &m_search, ImGuiInputTextFlags_EnterReturnsTrue);
    constexpr std::size_t MOST = 5;
    const auto found = m_world.find(m_search, MOST);
    const WorldMap::Town* picked = isSent && !found.empty() ? found.front() : nullptr;
    for (std::size_t i = 0; i < found.size(); ++i)
        if (ImGui::Selectable(std::format("{}, {}##{}", found[i]->name, found[i]->country, i).c_str())) picked = found[i];
    if (!m_search.empty() && found.empty()) ImGui::TextDisabled("Only larger towns are on this map.");
    if (picked == nullptr) return;
    constexpr double HIGH = 0.9; // Degrees
    m_view.show(picked->place, HIGH);
    m_search.clear();
}

void Scene_NewLocation::drawChoice()
{
    if (m_isDrawing) ImGui::TextUnformatted("Drag on the map to draw it.");
    else if (ImGui::Button(m_region ? "Draw another region" : "Draw a region", { -1.0f, 0.0f })) m_isDrawing = true;
    if (!m_region)
    {
        ImGui::TextDisabled("%s", "Drag the map to move it, and use the wheel to come closer. Dragging with Shift held draws as well.");
        return;
    }

    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Name");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("##Name", &m_region->title)) m_isNamed = !m_region->title.empty();
    m_region->name = Locations::nameFor(m_region->title);

    // How large, in tiles
    const float button = ImGui::GetFrameHeight();
    const auto  stepper = [&](const char* label, int& tiles)
    {
        ImGui::PushID(label);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s  %.0f km", label, tiles * KM);
        ImGui::SameLine(ImGui::GetContentRegionMax().x - 2.0f * button - ImGui::GetStyle().ItemSpacing.x);
        ImGui::PushButtonRepeat(true);
        const int before = tiles;
        if (ImGui::Button("-", { button, button })) --tiles;
        ImGui::SameLine();
        if (ImGui::Button("+", { button, button })) ++tiles;
        ImGui::PopButtonRepeat();
        ImGui::PopID();
        tiles = std::clamp(tiles, Region::SMALLEST, Region::LARGEST);
        if (tiles != before) changed();
    };
    stepper("West to east", m_region->cols);
    stepper("North to south", m_region->rows);

    ImGui::TextDisabled("About %.0f MB, and what has to be downloaded for it.", std::ceil(m_region->rows * m_region->cols * MB_PER_TILE));
    std::string problem = m_region->problem();
    if (problem.empty() && m_builder->locations().isTaken(m_region->name)) problem = "There is already a location with this name.";
    if (!problem.empty()) ImGui::TextUnformatted(problem.c_str());
    ImGui::BeginDisabled(!problem.empty() || m_builder->isBusy() || !m_builder->landfall().isReady());
    if (ImGui::Button("Build it", { -1.0f, 0.0f })) build();
    ImGui::EndDisabled();
}

void Scene_NewLocation::drawWork()
{
    const ImVec4 highlight = PanelStyle::toImGui(Theme::color("major-title"));
    if (m_builder->isBusy())
    {
        ImGui::Separator();
        const int dots = static_cast<int>(ImGui::GetTime() * 2.0) % 4;
        ImGui::TextColored(highlight, "Building %s%s", m_builder->region().title.c_str(), std::string(dots, '.').c_str());
        ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize("00:00").x);
        ImGui::TextDisabled("%s", m_builder->took().c_str());
        constexpr std::size_t LAST = 4; // Lines
        const auto& lines = m_builder->lines();
        for (std::size_t i = lines.size() - std::min(lines.size(), LAST); i < lines.size(); ++i) ImGui::TextUnformatted(lines[i].c_str());
        if (!m_builder->progress().empty()) ImGui::TextDisabled("%s", m_builder->progress().c_str());
        ImGui::TextDisabled("%s", "You can go and play meanwhile. Leaving the game stops it.");
        if (ImGui::Button("Stop")) m_builder->stop();
    }
    else if (!m_builder->trouble().empty())
    {
        ImGui::Separator();
        ImGui::TextUnformatted(m_builder->trouble().c_str());
    }
    else if (!m_builder->finished().empty())
    {
        const auto& all = m_builder->locations().all();
        const auto  made = std::ranges::find(all, m_builder->finished(), &Location::name);
        if (made == all.end()) return;
        ImGui::Separator();
        ImGui::TextColored(highlight, "%s is ready", made->title.c_str());
        ImGui::TextDisabled("%s", "From now on, New Game lists it.");
        if (ImGui::Button("Go there now"))
            m_next = [this, level = made->level] { m_game.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(m_game, level), false, true); };
    }
}

// -------------------------------------------------------------------------
// The map
// -------------------------------------------------------------------------

void Scene_NewLocation::paintLand()
{
    if (m_painted == m_view) return;
    const std::vector<std::uint8_t> land = m_world.paint(m_view);
    m_pixels.resize(land.size() * 4);
    #pragma omp parallel for
    for (std::size_t i = 0; i < land.size(); ++i)
    {
        const int share = land[i];
        const auto mix = [&](int sea, int dry) { return static_cast<std::uint8_t>(sea + (dry - sea) * share / 255); };
        m_pixels[4 * i] = mix(SEA.r, LAND.r), m_pixels[4 * i + 1] = mix(SEA.g, LAND.g), m_pixels[4 * i + 2] = mix(SEA.b, LAND.b), m_pixels[4 * i + 3] = 255;
    }
    const sf::Vector2u size(static_cast<unsigned>(m_view.size.x), static_cast<unsigned>(m_view.size.y));
    if (m_landPicture.getSize() != size && !m_landPicture.resize(size)) return;
    m_landPicture.update(m_pixels.data());
    m_painted = m_view;
}

void Scene_NewLocation::write(Renderer2D& renderer, const std::string& words, sf::Vector2f place, float height, sf::Color colour)
{
    sf::Text text(Assets::Instance().getFont("Good"), sf::String::fromUtf8(words.begin(), words.end()),
                  static_cast<unsigned>(std::round(height * static_cast<float>(m_view.unit))));
    place = { std::round(place.x), std::round(place.y) };
    text.setFillColor(sf::Color(255, 255, 255, 110));
    for (const sf::Vector2f offset : { sf::Vector2f(-1, 0), sf::Vector2f(1, 0), sf::Vector2f(0, -1), sf::Vector2f(0, 1) })
    {
        text.setPosition(place + offset * std::max(static_cast<float>(m_view.unit), 1.0f));
        renderer.draw(text);
    }
    text.setPosition(place);
    text.setFillColor(colour);
    renderer.draw(text);
}

void Scene_NewLocation::drawGrid(Renderer2D& renderer)
{
    const double scale = m_view.scale / m_view.unit;
    const double step  = scale > 9.0 ? 1.0 : 10.0;
    const glm::dvec2 topLeft = m_view.toMap({ 0.0, 0.0 }), bottomRight = m_view.toMap(m_view.size);
    const double north = std::min(topLeft.x, 90.0), south = std::max(bottomRight.x, -90.0), west = std::max(topLeft.y, -180.0), east = std::min(bottomRight.y, 180.0);
    const auto line = [&](glm::dvec2 from, glm::dvec2 to)
    {
        const sf::Vector2f a = toSfml(glm::round(m_view.toScreen(from))), b = toSfml(glm::round(m_view.toScreen(to)));
        sf::RectangleShape shape({ std::max(b.x - a.x, 1.0f), std::max(b.y - a.y, 1.0f) });
        shape.setPosition(a);
        shape.setFillColor(sf::Color(INK.r, INK.g, INK.b, scale > 40.0 ? 60 : 32));
        renderer.draw(shape);
    };
    for (double lon = std::ceil(west / step) * step; lon <= east; lon += step) line({ north, lon }, { south, lon });
    for (double lat = std::ceil(south / step) * step; lat <= north; lat += step) line({ lat, west }, { lat, east });
}

void Scene_NewLocation::drawTowns(Renderer2D& renderer)
{
    const double     rank = std::log2(m_view.scale / m_view.unit) * 1.5 - 4.0;
    const glm::dvec2 topLeft = m_view.toMap({ 0.0, 0.0 }), bottomRight = m_view.toMap(m_view.size);
    const float      unit = static_cast<float>(m_view.unit);
    constexpr float  HEIGHT = 15.0f;
    std::vector<sf::FloatRect> taken;
    for (const WorldMap::Town& town : m_world.towns())
    {
        if (town.rank > rank) break;
        if (town.place.x > topLeft.x || town.place.x < bottomRight.x || town.place.y < topLeft.y || town.place.y > bottomRight.y) continue;
        const sf::Vector2f at = toSfml(m_view.toScreen(town.place));
        const sf::Text     text(Assets::Instance().getFont("Good"), sf::String::fromUtf8(town.name.begin(), town.name.end()), static_cast<unsigned>(std::round(HEIGHT * unit)));
        const sf::FloatRect room({ at.x - 4.0f * unit, at.y - 11.0f * unit }, { text.getLocalBounds().size.x + 20.0f * unit, 22.0f * unit });
        if (std::ranges::any_of(taken, [&](const sf::FloatRect& other) { return other.findIntersection(room).has_value(); })) continue;
        taken.push_back(room);
        sf::CircleShape dot(3.0f * unit, 12);
        dot.setPosition(at - sf::Vector2f(3.0f, 3.0f) * unit);
        dot.setFillColor(INK);
        renderer.draw(dot);
        write(renderer, town.name, at + sf::Vector2f(8.0f, -0.62f * HEIGHT) * unit, HEIGHT);
    }
}

void Scene_NewLocation::frame(Renderer2D& renderer, const std::array<double, 4>& outline, float thick, sf::Color fill)
{
    const auto [north, west, south, east] = outline;
    const float unit = static_cast<float>(m_view.unit), SMALLEST = 7.0f * unit; // From afar it still has to be seen
    sf::Vector2f from = toSfml(m_view.toScreen({ north, west })), size = toSfml(m_view.toScreen({ south, east })) - from;
    if (size.x < SMALLEST || size.y < SMALLEST)
    {
        const sf::Vector2f middle = from + size / 2.0f;
        size = { std::max(size.x, SMALLEST), std::max(size.y, SMALLEST) };
        from = middle - size / 2.0f;
    }
    sf::RectangleShape shape(size);
    shape.setPosition(from);
    shape.setFillColor(fill);
    shape.setOutlineColor(sf::Color(fill.r, fill.g, fill.b));
    shape.setOutlineThickness(-std::max(std::round(thick * unit), 1.0f));
    renderer.draw(shape);
}

void Scene_NewLocation::drawRegions(Renderer2D& renderer)
{
    const auto faded = [](sf::Color colour, std::uint8_t alpha) { colour.a = alpha; return colour; };
    const auto label = [&](const std::array<double, 4>& outline, const std::string& title, sf::Color colour)
    {
        constexpr double CLOSE = 20.0; // Pixels per degree
        if (m_view.scale / m_view.unit < CLOSE) return;
        const float unit = static_cast<float>(m_view.unit);
        write(renderer, title, toSfml(m_view.toScreen({ outline[0], outline[1] })) - sf::Vector2f(0.0f, 24.0f) * unit, 17.0f, colour);
    };
    for (const Location& location : m_builder->locations().all())
    {
        if (location.outline == std::array<double, 4>{}) continue;
        frame(renderer, location.outline, 2.0f, faded(MADE, 40));
        label(location.outline, location.title, MADE);
    }
    if (m_builder->isBusy())
    {
        const float pulse = 0.5f + 0.5f * std::sin(m_lastTime * 3.0f);
        frame(renderer, m_builder->region().outline(), 2.0f, faded(REGION, static_cast<std::uint8_t>(30.0f + 60.0f * pulse)));
    }
    if (m_region)
    {
        frame(renderer, m_region->outline(), 3.0f, faded(REGION, 50));
        label(m_region->outline(), m_region->title, REGION);
    }
}

void Scene_NewLocation::sRender()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(SEA.r / 255.0f, SEA.g / 255.0f, SEA.b / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!m_missing.empty()) return;

    paintLand();
    Renderer2D& renderer = m_game.renderer2D();
    renderer.begin(m_game.window().getSize());
    renderer.draw(sf::Sprite(m_landPicture));
    drawGrid(renderer);
    drawTowns(renderer);
    drawRegions(renderer);
    const float unit = static_cast<float>(m_view.unit);
    const glm::dvec2 under = m_view.toMap(m_mouse);
    const bool isOnMap = m_mouse.x < m_view.size.x && std::abs(under.x) <= 90.0 && std::abs(under.y) <= 180.0;
    if (isOnMap) write(renderer, coordinates(under), { 16.0f * unit, static_cast<float>(m_view.size.y) - 32.0f * unit }, 15.0f);
    renderer.end();
}
