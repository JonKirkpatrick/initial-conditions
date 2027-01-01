#include <GL/glew.h>
#include "scenes/Scene_Landmarks.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "environment/RegionInfo.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_stdlib.h"
#include "ui/MapText.h"
#include "ui/PanelStyle.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <string_view>

namespace {

const sf::Color MADE(46, 110, 72), MISSING(184, 67, 31), PLACE(104, 112, 122), MAKING(226, 160, 28);
constexpr float PIN = 7.0f; // Pixels of a screen 1080 high: its radius

sf::Vector2f toSfml(glm::dvec2 v) { return sf::Vector2f(sf::Vector2<double>(v.x, v.y)); }

std::string lower(std::string text)
{
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

const char* nameOf(Landmark::Kind kind)
{
    switch (kind)
    {
    case Landmark::Kind::Building:   return "Building";
    case Landmark::Kind::Bridge:     return "Bridge";
    case Landmark::Kind::Lighthouse: return "Lighthouse";
    case Landmark::Kind::Monument:   return "Monument";
    case Landmark::Kind::Castle:     return "Castle";
    case Landmark::Kind::Tower:      return "Tower";
    case Landmark::Kind::Artwork:    return "Work of art";
    case Landmark::Kind::Other:      break;
    }
    return "Landmark";
}

/// How long and how wide it is.
glm::vec2 extent(const Landmark& landmark)
{
    glm::vec2 low(0.0f), high(0.0f);
    if (!landmark.shape.empty()) low = high = landmark.shape.front();
    for (const glm::vec2 point : landmark.shape) low = glm::min(low, point), high = glm::max(high, point);
    const glm::vec2 size = high - low;
    return { std::max(size.x, size.y), std::min(size.x, size.y) };
}

bool isWithin(glm::vec2 point, const Landmark& landmark)
{
    bool isIn = false;
    for (std::size_t i = 0, j = landmark.shape.size() - 1; i < landmark.shape.size(); j = i++)
    {
        const glm::vec2 a = landmark.inWorld(landmark.shape[i]), b = landmark.inWorld(landmark.shape[j]);
        if ((a.y > point.y) != (b.y > point.y) && point.x < a.x + (point.y - a.y) / (b.y - a.y) * (b.x - a.x)) isIn = !isIn;
    }
    return isIn;
}

} // namespace

Scene_Landmarks::Scene_Landmarks(GameEngine& game, const Location& location, std::shared_ptr<LandmarkBuilder> builder)
    : Scene(game)
    , m_builder(std::move(builder))
    , m_region(location.land)
    , m_title(location.title)
    , m_models(loadLandmarkModels("landmarks.json"))
    , m_map(loadMapLook("./minimap.json").day)
{
    registerAction(sf::Mouse::Button::Left, InputAction::LeftClick);
    registerAction(sf::Keyboard::Scancode::Escape, InputAction::Quit);
    registerAction(sf::Keyboard::Scancode::Up, InputAction::Up);
    registerAction(sf::Keyboard::Scancode::Down, InputAction::Down);
    registerAction(PadButton::Menu, InputAction::Quit);
    registerAction(PadButton::B, InputAction::Quit);
    registerAction(PadButton::X, InputAction::Action);
    registerAction(PadButton::PadUp, InputAction::Up);
    registerAction(PadButton::PadDown, InputAction::Down);

    try { load(location); }
    catch (const std::exception& error) { m_missing = error.what(); }
    filter();
    lookAtShelf();
}

Scene_Landmarks::~Scene_Landmarks() { m_isStopped = true; } // The future waits for the rest

void Scene_Landmarks::load(const Location& location)
{
    const TerrainManifest land = TerrainManifest::loadFromFile(location.land);
    const RegionInfo      info = RegionInfo::of(*land.region);
    m_credits   = info.credits;
    m_landmarks = landmarksOf(*land.region);
    m_view.land = glm::dvec2(info.cols, info.rows) * Region::TILE;

    const RegionPicture small = RegionPicture::of(*land.region);
    if (small.width > 0)
    {
        LandPicture picture{ small.width, small.height, static_cast<float>(m_view.land.x / small.width), {} };
        for (std::size_t i = 0; i < small.pixels.size(); i += 3) picture.pixels.insert(picture.pixels.end(), { small.pixels[i], small.pixels[i + 1], small.pixels[i + 2], 255 });
        m_map.setLand(picture);
    }
    m_painting = std::async(std::launch::async, [this, land, colours = loadMapLook("./minimap.json").day]
    {
        constexpr int SIDE = 4096; // Pixels. Any graphics card can take that
        Painted painted{ paintLand(land, colours, SIDE, m_done, m_isStopped), {} };
        if (!m_isStopped) painted.roads = readRibbons(land.ribbons());
        return painted;
    });
}

void Scene_Landmarks::onEnter()
{
    AudioManager::Instance().music.playExclusive(Assets::Instance().getMusic("MusicTitle"));
    m_lastTime = 0.0f;
}

void Scene_Landmarks::onExit()
{
    AudioManager::Instance().music.stopAll();
    m_isPressed = false;
    m_pad       = {};
}

bool Scene_Landmarks::isTyping() const { return ImGui::GetIO().WantTextInput; }

void Scene_Landmarks::update()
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
    if (m_painting.valid() && m_painting.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        const Painted painted = m_painting.get();
        m_map.setLand(painted.land);
        m_map.setRoads(painted.roads);
    }

    const bool wasBusy = m_builder->isBusy();
    if (m_builder->update() || wasBusy != m_builder->isBusy()) lookAtShelf();

    m_view.size = mapSize();
    m_view.unit = static_cast<double>(height()) / 1080.0;
    if (std::exchange(m_isNew, false)) m_view.showAll();
    movePad(dt);
    m_view.keepInside();
    if (!m_isDragged) m_hovered = m_mouse.x < m_view.size.x ? landmarkAt(m_mouse) : std::nullopt;
    drawPanel();
}

// -------------------------------------------------------------------------
// What the player does
// -------------------------------------------------------------------------

void Scene_Landmarks::sDoAction(const Action& action)
{
    if (action.name() == InputAction::LeftClick && action.type() == "END")
    {
        // A click is a press that hasn't moved the map
        if (m_isPressed && !m_isDragged)
        {
            if (const auto found = landmarkAt(m_pressedAt)) select(*found, false);
            else m_selected.reset();
        }
        m_isPressed = m_isDragged = false;
    }
    if (action.type() != "START") return;

    if (action.name() == InputAction::Quit) m_next = [this] { m_game.changeScene("MENU", nullptr, true, false); };
    else if (action.name() == InputAction::Action && m_selected && !isMade(m_landmarks[*m_selected])) make();
    else if (action.name() == InputAction::Up)   step(-1);
    else if (action.name() == InputAction::Down) step(1);
    else if (action.name() == InputAction::MouseWheelScroll) m_view.zoom(std::exp(action.scrollDelta() * 0.22), m_mouse);
    else if (action.name() == InputAction::LeftClick)
    {
        m_mouse     = { action.pos().x, action.pos().y };
        m_isPressed = m_mouse.x < m_view.size.x;
        m_isDragged = false;
        m_pressedAt = m_dragFrom = m_mouse;
    }
    else if (action.name() == InputAction::MouseMove)
    {
        constexpr double STILL = 5.0; // Pixels that a hand may move while it clicks
        m_mouse = { action.pos().x, action.pos().y };
        if (!m_isPressed) return;
        if (glm::distance(m_mouse, m_pressedAt) > STILL * m_view.unit) m_isDragged = true;
        if (!m_isDragged) return;
        m_view.middle += m_view.toWorld(m_dragFrom) - m_view.toWorld(m_mouse);
        m_view.keepInside();
        m_dragFrom = m_mouse;
    }
}

void Scene_Landmarks::movePad(float dt)
{
    constexpr double SPEED = 0.9, ZOOM = 1.8; // Heights of the screen per second, and how quickly it zooms
    m_view.middle += glm::dvec2(m_pad.left.x, m_pad.left.y) * SPEED * m_view.size.y * m_view.scale * double(dt);
    if (m_pad.gas != m_pad.brake) m_view.zoom(std::exp((m_pad.gas - m_pad.brake) * ZOOM * dt), m_view.size / 2.0);
}

std::optional<std::size_t> Scene_Landmarks::landmarkAt(glm::dvec2 pixel) const
{
    std::optional<std::size_t> nearest;
    double away = 1.8 * PIN * m_view.unit;
    for (std::size_t i = 0; i < m_landmarks.size(); ++i)
        if (const double distance = glm::distance(m_view.toScreen(m_landmarks[i].at), pixel); distance < away) away = distance, nearest = i;
    if (nearest) return nearest;
    const glm::vec2 place = m_view.toWorld(pixel);
    for (std::size_t i = 0; i < m_landmarks.size(); ++i)
        if (m_landmarks[i].isClosed && isWithin(place, m_landmarks[i])) return i;
    return std::nullopt;
}

void Scene_Landmarks::filter()
{
    m_listed.clear();
    const std::string letters = lower(m_search);
    for (std::size_t i = 0; i < m_landmarks.size(); ++i)
        if (lower(m_landmarks[i].name).contains(letters) || lower(m_landmarks[i].english).contains(letters)) m_listed.push_back(i);
}

void Scene_Landmarks::select(std::size_t index, bool isShown)
{
    m_selected   = index;
    m_isToScroll = !isShown || m_isToScroll;
    if (!isShown) return;
    constexpr double NEAR = 2.5, ROOM = 2.5; // Metres per pixel of a screen 1080 high, and how much more than itself is seen of a large one
    const double whole = extent(m_landmarks[index]).x * ROOM / std::min(m_view.size.x, m_view.size.y);
    m_view.middle = m_landmarks[index].at;
    m_view.scale  = std::max(std::min(m_view.scale, NEAR / m_view.unit), whole);
    m_view.keepInside();
}

void Scene_Landmarks::step(int by)
{
    if (m_listed.empty()) return;
    const auto now   = m_selected ? std::ranges::find(m_listed, *m_selected) : m_listed.end();
    const int  count = static_cast<int>(m_listed.size());
    const int  next  = now == m_listed.end() ? (by > 0 ? 0 : count - 1) : (static_cast<int>(now - m_listed.begin()) + by + count) % count;
    m_isToScroll = true;
    select(m_listed[static_cast<std::size_t>(next)], true);
}

// -------------------------------------------------------------------------
// The panel
// -------------------------------------------------------------------------

float Scene_Landmarks::panelWidth() const { return std::round(std::min(m_game.readingFont()->FontSize * 23.0f, static_cast<float>(width()) * 0.42f)); }

glm::dvec2 Scene_Landmarks::mapSize() const { return { static_cast<double>(width()) - panelWidth(), static_cast<double>(height()) }; }

void Scene_Landmarks::drawPanel()
{
    ImFont* font = m_game.readingFont();
    const PanelStyle style(font, 1.0f);
    constexpr float SMALL = 0.62f;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::SetNextWindowPos({ static_cast<float>(width()) - panelWidth(), 0.0f });
    ImGui::SetNextWindowSize({ panelWidth(), static_cast<float>(height()) });
    ImGui::Begin("##Landmarks", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse
                                             | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "%s", m_title.c_str());
    if (!m_missing.empty()) ImGui::TextUnformatted(m_missing.c_str());
    else if (m_landmarks.empty())
        ImGui::TextUnformatted("This region lists no landmarks. Either the map knows none here, or an older Landfall made the region. To make it again, delete it under New Game and add it once more.");
    else
    {
        const auto made = std::ranges::count_if(m_landmarks, [&](const Landmark& one) { return isMade(one); });
        ImGui::TextDisabled("%zu landmarks, %td of them made", m_landmarks.size(), made);
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputTextWithHint("##Search", "Find one", &m_search)) filter();
        drawList(std::round(static_cast<float>(height()) * (m_selected && m_made.contains(m_landmarks[*m_selected].id) ? 0.26f : 0.42f))); // Room for its picture
        drawFacts();
    }
    ImGui::Spacing();
    if (ImGui::Button("Back to the menu")) m_next = [this] { m_game.changeScene("MENU", nullptr, true, false); };

    ImGui::SetWindowFontScale(SMALL);
    constexpr std::size_t MOST = 4, LONGEST = 600; // Lines and bytes, as the file may come from anyone
    for (std::size_t i = 0; i < std::min(m_credits.size(), MOST); ++i) ImGui::TextDisabled("%.*s", static_cast<int>(std::min(m_credits[i].size(), LONGEST)), m_credits[i].c_str());
    ImGui::SetWindowFontScale(1.0f);
    ImGui::PopTextWrapPos();
    ImGui::End();
    ImGui::PopStyleVar();
}

void Scene_Landmarks::drawList(float height)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.18f));
    ImGui::BeginChild("##List", { 0.0f, height });
    const float line = ImGui::GetTextLineHeight(), dot = line * 0.22f;
    if (m_listed.empty()) ImGui::TextDisabled("None is called that.");
    for (const std::size_t index : m_listed)
    {
        const Landmark& landmark = m_landmarks[index];
        const ImVec2    at       = ImGui::GetCursorScreenPos();
        ImGui::PushID(static_cast<int>(index));
        if (ImGui::Selectable("##One", m_selected == index, 0, { 0.0f, line })) select(index, true);
        if (m_isToScroll && m_selected == index) ImGui::SetScrollHereY(), m_isToScroll = false;
        ImGui::PopID();
        const sf::Color colour = colourOf(landmark);
        ImDrawList*     draw   = ImGui::GetWindowDrawList();
        draw->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, dot * 1.4f, IM_COL32_WHITE);
        draw->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, dot, IM_COL32(colour.r, colour.g, colour.b, 255));
        draw->AddText({ at.x + line * 1.1f, at.y }, ImGui::GetColorU32(ImGuiCol_Text), landmark.name.c_str());
    }
    m_isToScroll = false;
    ImGui::EndChild();
    ImGui::PopStyleColor();
}

void Scene_Landmarks::drawFacts()
{
    if (!m_selected)
    {
        ImGui::TextDisabled("%s", "Click one on the map or in the list. Drag the map to move it, and use the wheel to come closer.");
        const auto legend = [](const sf::Color& colour, const char* words)
        {
            const float  line = ImGui::GetTextLineHeight();
            const ImVec2 at   = ImGui::GetCursorScreenPos();
            ImGui::GetWindowDrawList()->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, line * 0.31f, IM_COL32_WHITE);
            ImGui::GetWindowDrawList()->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, line * 0.22f, IM_COL32(colour.r, colour.g, colour.b, 255));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + line * 1.1f);
            ImGui::TextUnformatted(words);
        };
        legend(MADE, "It has a model");
        if (m_builder->isBusy()) legend(MAKING, "Your agent is making it");
        legend(MISSING, "Nobody has made it yet");
        legend(PLACE, "It can't be made yet");
        return;
    }
    const Landmark& landmark = m_landmarks[*m_selected];
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "%s", landmark.name.c_str());
    if (!landmark.english.empty()) ImGui::TextUnformatted(landmark.english.c_str());

    const auto tag = [&](const char* key) { const auto found = landmark.tags.find(key); return found == landmark.tags.end() ? std::string() : found->second; };
    std::string what = nameOf(landmark.kind);
    if (const std::string building = tag("building"); landmark.kind == Landmark::Kind::Building && !building.empty() && building != "yes")
    {
        what = building; // Such as cathedral
        std::ranges::replace(what, '_', ' ');
        what[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(what[0])));
    }
    if (const glm::vec2 size = extent(landmark); landmark.isClosed) what += std::format(", {:.0f} by {:.0f} m", size.x, size.y);
    else if (!landmark.shape.empty()) what += std::format(", {:.0f} m long", size.x);
    ImGui::TextUnformatted(what.c_str());
    for (const auto& [key, label] : { std::pair{ "height", "Height" }, { "start_date", "Built" }, { "architect", "Architect" }, { "artist_name", "Artist" }, { "building:material", "Material" } })
        if (const std::string value = tag(key); !value.empty())
        {
            // A height is in metres, unless it says otherwise
            const bool isBare = std::string_view(key) == "height" && value.find_first_not_of("0123456789.") == std::string::npos;
            ImGui::TextUnformatted(std::format("{}: {}{}", label, value, isBare ? " m" : "").c_str());
        }

    drawMaking(landmark);
}

void Scene_Landmarks::drawMaking(const Landmark& landmark)
{
    LandmarkBuilder& builder = *m_builder;
    const bool isLast = builder.id() == landmark.id, isOwn = m_made.contains(landmark.id);
    drawPicture(landmark);
    if (isLast && builder.isBusy())
    {
        const int dots = static_cast<int>(ImGui::GetTime() * 2.0) % 4;
        ImGui::TextUnformatted((builder.progress() + std::string(dots, '.')).c_str());
        ImGui::TextDisabled("%s. You can leave, and play meanwhile.", builder.took().c_str());
        if (ImGui::Button("Stop")) builder.stop(), lookAtShelf();
        return;
    }
    if (isLast && !builder.missing().empty())
    {
        ImGui::TextUnformatted("This computer still needs:");
        for (const LandmarkBuilder::Missing& one : builder.missing())
        {
            ImGui::Bullet();
            ImGui::TextUnformatted((one.what + ". " + one.how).c_str());
        }
    }
    else if (isLast && !builder.trouble().empty()) ImGui::TextUnformatted(builder.trouble().c_str());

    if (m_models.contains(landmark.id)) return ImGui::TextDisabled("%s", "Its model comes with the game.");
    if (const std::string why = LandmarkBuilder::whyNot(landmark); !why.empty()) return ImGui::TextDisabled("%s", why.c_str());
    if (builder.isBusy()) return ImGui::TextDisabled("Busy with %s. One at a time.", builder.name().c_str());

    if (isOwn) ImGui::TextDisabled("%s", "Your agent made it. It stands in the world.");
    else ImGui::TextDisabled("%s", "Your Claude Code can model it from photos in Wikimedia Commons. That takes about five minutes.");
    if (ImGui::Button(isOwn ? "Make it again" : "Make it")) make();
    if (isOwn)
    {
        ImGui::SameLine();
        if (ImGui::Button("Put it away")) builder.shelf().putAway(landmark.id), lookAtShelf();
    }
    if (m_hasBefore)
    {
        if (isOwn) ImGui::SameLine();
        if (ImGui::Button(isOwn ? "The one before" : "Bring it back")) builder.shelf().bringBack(landmark.id), lookAtShelf();
    }
}

void Scene_Landmarks::drawPicture(const Landmark& landmark)
{
    if (m_pictured != landmark.id)
    {
        m_pictured  = landmark.id;
        m_hasBefore = m_builder->shelf().hasBefore(landmark.id);
        m_picture.reset();
        std::error_code error;
        if (const auto made = m_made.find(landmark.id); made != m_made.end() && std::filesystem::exists(made->second / "picture.png", error))
            if (sf::Image image; image.loadFromFile(made->second / "picture.png")) m_picture.emplace(image);
        if (m_picture) m_picture->setSmooth(true);
    }
    if (!m_picture) return;
    const sf::Vector2f size(m_picture->getSize());
    const float        wide = ImGui::GetContentRegionAvail().x * 0.8f; // So that the rest still fits below
    ImGui::Image(static_cast<ImTextureID>(m_picture->getNativeHandle()), { wide, wide * size.y / size.x });
}

// -------------------------------------------------------------------------
// Making them
// -------------------------------------------------------------------------

sf::Color Scene_Landmarks::colourOf(const Landmark& landmark) const
{
    if (m_builder->isBusy() && m_builder->id() == landmark.id) return MAKING;
    return isMade(landmark) ? MADE : LandmarkBuilder::whyNot(landmark).empty() ? MISSING : PLACE;
}

bool Scene_Landmarks::canMake(const Landmark& landmark) const
{
    return !m_builder->isBusy() && !m_models.contains(landmark.id) && LandmarkBuilder::whyNot(landmark).empty();
}

void Scene_Landmarks::make()
{
    if (m_selected && canMake(m_landmarks[*m_selected])) m_builder->start(m_region, m_landmarks[*m_selected]);
}

void Scene_Landmarks::lookAtShelf()
{
    m_made = m_builder->shelf().all();
    m_pictured.clear();
}

// -------------------------------------------------------------------------
// The map
// -------------------------------------------------------------------------

void Scene_Landmarks::drawShapes(Renderer2D& renderer)
{
    const float unit = static_cast<float>(m_view.unit);
    for (std::size_t i = 0; i < m_landmarks.size(); ++i)
    {
        const Landmark& landmark = m_landmarks[i];
        const bool      isChosen = m_selected == i || m_hovered == i;
        constexpr double LEAST   = 14.0; // Pixels. Smaller ones would hide behind their pins
        const double reach = extent(landmark).x / m_view.scale;
        const glm::dvec2 middle = m_view.toScreen(landmark.at);
        if (landmark.shape.empty() || reach < LEAST * unit || glm::any(glm::greaterThan(glm::abs(middle - m_view.size / 2.0), m_view.size / 2.0 + reach))) continue;

        const sf::Color colour = colourOf(landmark);
        const float     thick  = (isChosen ? 3.5f : 2.0f) * unit;
        const std::size_t sides = landmark.isClosed ? landmark.shape.size() : landmark.shape.size() - 1;
        for (std::size_t k = 0; k < sides; ++k)
        {
            const sf::Vector2f a = toSfml(m_view.toScreen(landmark.inWorld(landmark.shape[k]))), b = toSfml(m_view.toScreen(landmark.inWorld(landmark.shape[(k + 1) % landmark.shape.size()])));
            const sf::Vector2f way = b - a;
            if (way.lengthSquared() < 1.0e-4f) continue;
            sf::RectangleShape line({ way.length() + thick, thick }); // A little longer, which fills the corners
            line.setOrigin({ thick / 2.0f, thick / 2.0f });
            line.setPosition(a);
            line.setRotation(way.angle());
            line.setFillColor(colour);
            renderer.draw(line);
        }
    }
}

void Scene_Landmarks::drawPins(Renderer2D& renderer)
{
    const float unit = static_cast<float>(m_view.unit);
    const auto  isSeen = [&](glm::dvec2 at) { return at.x > -PIN && at.y > -PIN && at.x < m_view.size.x + PIN && at.y < m_view.size.y + PIN; };
    const auto  pin = [&](std::size_t i, float grow)
    {
        const Landmark&  landmark = m_landmarks[i];
        const glm::dvec2 at = m_view.toScreen(landmark.at);
        if (!isSeen(at)) return;
        const float radius = PIN * unit * grow;
        sf::CircleShape shape(radius, 24);
        shape.setOrigin({ radius, radius });
        shape.setPosition(toSfml(at));
        shape.setFillColor(colourOf(landmark));
        shape.setOutlineColor(sf::Color::White);
        shape.setOutlineThickness(2.0f * unit * grow);
        renderer.draw(shape);
    };
    // The most important ones on top, and the chosen one above all
    for (std::size_t i = m_landmarks.size(); i-- > 0;)
        if (m_selected != i && m_hovered != i) pin(i, 1.0f);
    if (m_hovered && m_hovered != m_selected) pin(*m_hovered, 1.25f);
    if (m_selected) pin(*m_selected, 1.5f);

    // Names, as far as there is room
    constexpr float       HEIGHT = 15.0f, BESIDE = 13.0f;
    constexpr std::size_t MOST   = 80;
    std::vector<sf::FloatRect> taken;
    std::size_t written = 0;
    const auto name = [&](std::size_t i, bool isSure)
    {
        const glm::dvec2 at = m_view.toScreen(m_landmarks[i].at);
        if (!isSeen(at)) return;
        const float    wide  = MapText::of(m_landmarks[i].name, HEIGHT, unit).getLocalBounds().size.x;
        const bool     isLeft = at.x + wide + 2.0f * BESIDE * unit > m_view.size.x; // It would go under the panel
        const sf::Vector2f place = toSfml(at) + sf::Vector2f(isLeft ? -BESIDE * unit - wide : BESIDE * unit, -0.62f * HEIGHT * unit);
        const sf::FloatRect room({ place.x - 4.0f * unit, place.y - 3.0f * unit }, { wide + 8.0f * unit, HEIGHT * 1.6f * unit });
        const auto hides = [&](const Landmark& other)
        {
            const sf::Vector2f pinAt = toSfml(m_view.toScreen(other.at)), reach(PIN * unit, PIN * unit);
            return &other != &m_landmarks[i] && room.findIntersection({ pinAt - reach, reach * 2.0f }).has_value();
        };
        if (!isSure && (std::ranges::any_of(taken, [&](const sf::FloatRect& other) { return other.findIntersection(room).has_value(); }) || std::ranges::any_of(m_landmarks, hides))) return;
        taken.push_back(room);
        ++written;
        if (isSure)
        {
            sf::RectangleShape plate(room.size);
            plate.setPosition(room.position);
            plate.setFillColor(sf::Color(255, 255, 255, 215));
            renderer.draw(plate);
        }
        MapText::write(renderer, m_landmarks[i].name, place, HEIGHT, unit);
    };
    if (m_selected) name(*m_selected, true);
    if (m_hovered && m_hovered != m_selected) name(*m_hovered, true);
    for (std::size_t i = 0; i < m_landmarks.size() && written < MOST; ++i)
        if (i != m_selected && i != m_hovered) name(i, false);
}

void Scene_Landmarks::drawScale(Renderer2D& renderer)
{
    const float  unit = static_cast<float>(m_view.unit);
    const double room = 170.0 * m_view.unit * m_view.scale; // Metres
    double length = std::pow(10.0, std::floor(std::log10(room)));
    for (const double more : { 5.0, 2.0 })
        if (length * more <= room) { length *= more; break; }
    const sf::Vector2f from(16.0f * unit, static_cast<float>(m_view.size.y) - 20.0f * unit);
    sf::RectangleShape bar({ static_cast<float>(length / m_view.scale), 4.0f * unit });
    bar.setPosition(from);
    bar.setFillColor(MapText::INK);
    renderer.draw(bar);
    MapText::write(renderer, length >= 1000.0 ? std::format("{:.0f} km", length / 1000.0) : std::format("{:.0f} m", length), from - sf::Vector2f(0.0f, 24.0f * unit), 15.0f, unit);
}

void Scene_Landmarks::sRender()
{
    if (m_missing.empty()) m_map.render(m_view, m_game.renderer2D());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glClearColor(0.3f, 0.4f, 0.47f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!m_missing.empty()) return;

    Renderer2D& renderer = m_game.renderer2D();
    renderer.begin(m_game.window().getSize());
    renderer.drawRenderedTexture(m_map.texture(), { { 0.0f, 0.0f }, toSfml(m_view.size) });
    drawShapes(renderer);
    drawPins(renderer);
    drawScale(renderer);
    const float unit = static_cast<float>(m_view.unit);
    if (m_painting.valid()) MapText::write(renderer, std::format("Drawing the map  {:.0f} %", m_done.load() * 100.0f), { 16.0f * unit, 14.0f * unit }, 17.0f, unit);
    renderer.end();
}
