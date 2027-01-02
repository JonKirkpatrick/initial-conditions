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

const sf::Color MADE(46, 110, 72), MISSING(184, 67, 31), PLACE(104, 112, 122), MAKING(226, 160, 28), READY(124, 72, 170), SHARED(38, 110, 190);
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

void explain(const sf::Color& colour, const char* words)
{
    const float  line = ImGui::GetTextLineHeight();
    const ImVec2 at   = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, line * 0.31f, IM_COL32_WHITE);
    ImGui::GetWindowDrawList()->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, line * 0.22f, IM_COL32(colour.r, colour.g, colour.b, 255));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + line * 1.1f);
    ImGui::TextUnformatted(words);
}

std::string duration(double minutes) { return minutes < 1.5 ? "a minute" : minutes < 90.0 ? std::format("{:.0f} minutes", minutes) : std::format("{:.1f} hours", minutes / 60.0); }

std::string tokens(double count) { return count < 1.0e6 ? std::format("{:.0f},000 tokens", std::max(count / 1000.0, 1.0)) : std::format("{:.1f} million tokens", count / 1.0e6); }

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

Scene_Landmarks::Scene_Landmarks(GameEngine& game, const Location& location, std::shared_ptr<LandmarkBuilder> builder, std::shared_ptr<LandmarkQueue> queue,
                                 std::shared_ptr<SharedLibrary> library)
    : Scene(game)
    , m_builder(std::move(builder))
    , m_queue(std::move(queue))
    , m_library(std::move(library))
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
    registerAction(sf::Keyboard::Scancode::Tab, InputAction::SwitchView);
    registerAction(PadButton::Y, InputAction::SwitchView);
    registerAction(PadButton::A, InputAction::Interact);
    registerAction(PadButton::PadLeft, InputAction::MoveLeft);
    registerAction(PadButton::PadRight, InputAction::MoveRight);
    registerAction(PadButton::PadUp, InputAction::Up);
    registerAction(PadButton::PadDown, InputAction::Down);

    try { load(location); }
    catch (const std::exception& error) { m_missing = error.what(); }
    filter();
    lookAtShelf();
    if (!m_landmarks.empty()) m_queue->look(m_region), m_library->refresh();
    m_isMany = m_queue->isWorking() && m_queue->isAbout(m_region);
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

    if (m_queue->update()) lookAtShelf();
    if (m_library->update()) lookAtShelf();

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
        if (m_isPressed && !m_isDragged && !m_form.isOpen())
        {
            if (const auto found = landmarkAt(m_pressedAt)) select(*found, false);
            else m_selected.reset();
        }
        m_isPressed = m_isDragged = false;
    }
    if (action.type() != "START") return;
    if (m_form.isOpen() && action.name() != InputAction::MouseWheelScroll && action.name() != InputAction::LeftClick && action.name() != InputAction::MouseMove)
    {
        if (action.name() == InputAction::Quit) m_form.close();
        return; // Only the map goes on
    }

    if (action.name() == InputAction::Quit) m_next = [this] { m_game.changeScene("MENU", nullptr, true, false); };
    else if (action.name() == InputAction::SwitchView) turnPage();
    else if (m_isMany && action.name() == InputAction::Action) goOn();
    else if (m_isMany && action.name() == InputAction::Interact && m_selected) toggle(*m_selected);
    else if (m_isMany && action.name() == InputAction::MoveLeft) --m_most, m_isSure = false;
    else if (m_isMany && action.name() == InputAction::MoveRight) ++m_most, m_isSure = false;
    else if (action.name() == InputAction::Action && m_selected && !isMade(m_landmarks[*m_selected]))
    {
        const Landmark& landmark = m_landmarks[*m_selected];
        if (const SharedAsset* asset = shared(landmark)) m_library->keep(*asset, landmark.id);
        else make();
    }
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
    if (m_form.isOpen()) m_form.draw();
    else if (!m_missing.empty()) ImGui::TextUnformatted(m_missing.c_str());
    else if (m_landmarks.empty())
        ImGui::TextUnformatted("This region lists no landmarks. Either the map knows none here, or an older Landfall made the region. To make it again, delete it under New Game and add it once more.");
    else
    {
        const auto made = std::ranges::count_if(m_landmarks, [&](const Landmark& one) { return isMade(one); });
        ImGui::TextDisabled("%zu landmarks, %td of them made", m_landmarks.size(), made);
        if (ImGui::Button(m_isMany ? "One at a time" : "Make many")) turnPage();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::InputTextWithHint("##Search", "Find one", &m_search)) filter();
        if (m_isMany)
        {
            drawList(std::round(static_cast<float>(height()) * 0.3f));
            drawMany();
        }
        else drawList(std::round(static_cast<float>(height()) * (m_selected && m_made.contains(m_landmarks[*m_selected].id) ? 0.26f : 0.38f))); // Room for its picture
        if (!m_isMany) drawFacts();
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
        const LandmarkQueue::Known* known = m_isMany ? this->known(landmark) : nullptr;
        const bool hasBox = known && known->isToBeMade && !m_queue->isWorking();
        if (ImGui::Selectable("##One", m_selected == index, 0, { 0.0f, line }))
        {
            if (hasBox && ImGui::GetIO().MousePos.x < at.x + line * 2.1f && ImGui::GetIO().MousePos.x > at.x + line * 1.05f) toggle(index);
            else select(index, true);
        }
        if (m_isToScroll && m_selected == index) ImGui::SetScrollHereY(), m_isToScroll = false;
        ImGui::PopID();
        const sf::Color colour = colourOf(landmark);
        ImDrawList*     draw   = ImGui::GetWindowDrawList();
        draw->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, dot * 1.4f, IM_COL32_WHITE);
        draw->AddCircleFilled({ at.x + line * 0.5f, at.y + line * 0.5f }, dot, IM_COL32(colour.r, colour.g, colour.b, 255));
        if (hasBox)
        {
            const ImVec2 low{ at.x + line * 1.2f, at.y + line * 0.14f }, high{ low.x + line * 0.72f, low.y + line * 0.72f };
            draw->AddRect(low, high, ImGui::GetColorU32(ImGuiCol_Text), line * 0.12f, 0, line * 0.07f);
            const ImVec2 tick[] = { { low.x + line * 0.14f, low.y + line * 0.36f }, { low.x + line * 0.30f, low.y + line * 0.54f }, { low.x + line * 0.60f, low.y + line * 0.16f } };
            if (*known->isToBeMade) draw->AddPolyline(tick, 3, ImGui::GetColorU32(ImGuiCol_Text), 0, line * 0.12f);
        }
        const bool isFaint = m_isMany && !isMade(landmark) && !(known && known->isToBeMade.value_or(false));
        draw->AddText({ at.x + line * (m_isMany ? 2.15f : 1.1f), at.y }, ImGui::GetColorU32(isFaint ? ImGuiCol_TextDisabled : ImGuiCol_Text), landmark.name.c_str());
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
        explain(MADE, "It has a model");
        if (m_builder->isBusy() || m_queue->isWorking()) explain(MAKING, "Your agent is at it");
        if (!ticked().empty()) explain(READY, "There are good photos of it");
        if (std::ranges::any_of(m_landmarks, [&](const Landmark& one) { return shared(one) != nullptr; })) explain(SHARED, "Somebody has shared one");
        explain(MISSING, "Nobody has made it yet");
        explain(PLACE, "It can't be made yet");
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
    const SharedAsset* asset = shared(landmark);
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
    if (asset) drawShared(landmark, *asset);
    if (const std::string why = LandmarkBuilder::whyNot(landmark); asset && !why.empty()) return;
    else if (!why.empty()) return ImGui::TextDisabled("%s", why.c_str());
    if (builder.isBusy()) return ImGui::TextDisabled("Busy with %s. One at a time.", builder.name().c_str());
    if (m_queue->isWorking()) return ImGui::TextDisabled("Busy with the landmarks of %s. See Make many.", m_queue->regionName().c_str());

    if (isOwn) ImGui::TextDisabled("%s", builder.shelf().sharedVersion(landmark.id) > 0 ? "It is from the catalogue. It stands in the world." : "Your agent made it. It stands in the world.");
    else ImGui::TextDisabled("%s", "Your Claude Code can model it from photos in Wikimedia Commons. That takes about five minutes.");
    if (ImGui::Button(isOwn ? "Make it again" : asset ? "Make my own" : "Make it")) make();
    if (isOwn)
    {
        ImGui::SameLine();
        if (ImGui::Button("Put it away")) return builder.shelf().putAway(landmark.id), lookAtShelf();
    }
    if (m_hasBefore)
    {
        if (isOwn) ImGui::SameLine();
        if (ImGui::Button(isOwn ? "The one before" : "Bring it back")) return builder.shelf().bringBack(landmark.id), lookAtShelf();
    }
    if (isOwn && m_form.canShare() && builder.shelf().sharedVersion(landmark.id) == 0 && ImGui::Button("Share it with everyone")) share(landmark);
}

void Scene_Landmarks::drawPicture(const Landmark& landmark)
{
    const std::string wanted = (m_isMany ? "photos " : "") + landmark.id;
    if (m_pictured != wanted)
    {
        m_pictured  = wanted;
        m_hasBefore = m_builder->shelf().hasBefore(landmark.id);
        m_picture.reset();
        std::error_code error;
        if (const auto made = m_made.find(landmark.id); made != m_made.end() && std::filesystem::exists(made->second / "picture.png", error))
            if (sf::Image image; image.loadFromFile(made->second / "picture.png")) m_picture.emplace(image);
        if (const LandmarkQueue::Known* photos = m_isMany ? known(landmark) : nullptr; photos && std::filesystem::exists(photos->sheet, error))
            if (sf::Image image; image.loadFromFile(photos->sheet)) m_picture.emplace(image);
        if (const SharedAsset* asset = shared(landmark); asset && !m_library->picture(*asset).empty())
            if (sf::Image image; image.loadFromMemory(m_library->picture(*asset).data(), m_library->picture(*asset).size())) m_picture.emplace(image);
        if (m_picture) m_picture->setSmooth(true);
    }
    if (!m_picture) return;
    const sf::Vector2f size(m_picture->getSize());
    const auto         show = [&](float wide) { ImGui::Image(static_cast<ImTextureID>(m_picture->getNativeHandle()), { wide, wide * size.y / size.x }); };
    if (!m_isMany) return show(ImGui::GetContentRegionAvail().x * 0.8f); // So that the rest still fits below
    show(std::min(ImGui::GetContentRegionAvail().x, static_cast<float>(height()) * 0.2f * size.x / size.y));
    if (!ImGui::IsItemHovered() || !ImGui::BeginTooltip()) return;
    show(std::min(static_cast<float>(m_view.size.x) * 0.9f, static_cast<float>(height()) * 0.9f * size.x / size.y));
    ImGui::EndTooltip();
}

// -------------------------------------------------------------------------
// Making them
// -------------------------------------------------------------------------

sf::Color Scene_Landmarks::colourOf(const Landmark& landmark) const
{
    if (m_builder->isBusy() && m_builder->id() == landmark.id) return MAKING;
    if (m_queue->isWorking() && m_queue->id() == landmark.id) return MAKING;
    if (shared(landmark)) return SHARED;
    if (const LandmarkQueue::Known* photos = known(landmark); photos && photos->isToBeMade.value_or(false)) return READY;
    else if (photos && photos->state == "out") return PLACE;
    return isMade(landmark) ? MADE : LandmarkBuilder::whyNot(landmark).empty() ? MISSING : PLACE;
}

bool Scene_Landmarks::canMake(const Landmark& landmark) const
{
    return !m_builder->isBusy() && !m_queue->isWorking() && !m_models.contains(landmark.id) && LandmarkBuilder::whyNot(landmark).empty();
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
// Those that others have shared
// -------------------------------------------------------------------------

const SharedAsset* Scene_Landmarks::shared(const Landmark& landmark) const { return isMade(landmark) ? nullptr : m_library->catalogue().find(landmark); }

void Scene_Landmarks::drawShared(const Landmark& landmark, const SharedAsset& asset)
{
    if (m_library->isGetting(asset)) return ImGui::TextUnformatted(("On its way" + std::string(static_cast<int>(ImGui::GetTime() * 2.0) % 4, '.')).c_str());
    ImGui::TextUnformatted(std::format("{} has shared one. Your agent needn't make it.", asset.maker).c_str());
    if (const std::string why = m_library->whyNot(asset); !why.empty()) ImGui::TextUnformatted(why.c_str());
    if (ImGui::Button("Get it")) m_library->keep(asset, landmark.id);
}

void Scene_Landmarks::share(const Landmark& landmark)
{
    // Where others of this region are, if somebody has shared one
    std::string where = m_title;
    for (const Landmark& other : m_landmarks)
        if (const SharedAsset* asset = m_library->catalogue().find(other)) { where = asset->where; break; }
    m_form.open(landmark, m_made.at(landmark.id), where, m_library->catalogue());
}

void Scene_Landmarks::takeAll()
{
    for (const Landmark& landmark : m_landmarks)
        if (const SharedAsset* asset = shared(landmark)) m_library->keep(*asset, landmark.id);
}

// -------------------------------------------------------------------------
// Making many
// -------------------------------------------------------------------------

void Scene_Landmarks::turnPage()
{
    m_isMany = !m_isMany;
    m_isSure = false;
    m_pictured.clear();
}

const LandmarkQueue::Known* Scene_Landmarks::known(const Landmark& landmark) const
{
    return isMade(landmark) || shared(landmark) || !m_queue->isAbout(m_region) ? nullptr : m_queue->known(landmark.id);
}

std::vector<std::string> Scene_Landmarks::ticked() const
{
    std::vector<std::string> ids;
    for (const Landmark& landmark : m_landmarks)
        if (const LandmarkQueue::Known* one = known(landmark); one && one->isToBeMade.value_or(false)) ids.push_back(landmark.id);
    return ids;
}

void Scene_Landmarks::toggle(std::size_t index)
{
    m_isSure = false;
    if (const LandmarkQueue::Known* one = known(m_landmarks[index]); one && one->isToBeMade) m_queue->choose(m_landmarks[index].id, !*one->isToBeMade);
}

void Scene_Landmarks::goOn()
{
    if (m_queue->isWorking() || m_builder->isBusy() || !m_queue->isAbout(m_region)) return;
    std::vector<std::string> ids = ticked();
    if (m_queue->unchecked() > 0 && ids.empty()) return m_queue->find();
    if (ids.empty()) return;
    if (!std::exchange(m_isSure, !m_isSure)) return;
    ids.resize(std::min(ids.size(), static_cast<std::size_t>(std::max(m_most, 1))));
    m_queue->make(ids);
}

void Scene_Landmarks::drawMany()
{
    if (m_selected) drawVerdict(m_landmarks[*m_selected]);
    ImGui::Separator();
    if (m_library->waiting() > 0) ImGui::TextUnformatted(std::format("Getting those that are shared, {} to go", m_library->waiting()).c_str());
    else if (const auto count = std::ranges::count_if(m_landmarks, [&](const Landmark& one) { return shared(one) != nullptr; }); count > 0)
        if (ImGui::Button(count == 1 ? "Get the one that is shared" : std::format("Get the {} that are shared", count).c_str())) takeAll();
    if (m_queue->isWorking()) return drawWork();

    if (!m_queue->missing().empty()) ImGui::TextUnformatted("This computer still needs:");
    for (const LandmarkBuilder::Missing& one : m_queue->missing())
    {
        ImGui::Bullet();
        ImGui::TextUnformatted((one.what + ". " + one.how).c_str());
    }
    if (!m_queue->trouble().empty()) ImGui::TextUnformatted(m_queue->trouble().c_str());
    if (!m_queue->result().empty()) ImGui::TextUnformatted(m_queue->result().c_str());
    if (m_builder->isBusy()) return ImGui::TextDisabled("Busy with %s. One at a time.", m_builder->name().c_str());

    const std::size_t unchecked = m_queue->unchecked();
    if (unchecked > 0)
    {
        const LandmarkQueue::Price& one = m_queue->priceOfCheck();
        ImGui::TextDisabled("Nobody has looked for photos of %zu yet. That takes about %s, and little of your Claude plan: about $%.2f at the prices of the API.", unchecked,
                            duration(one.minutes * unchecked).c_str(), one.dollars * unchecked);
        if (ImGui::Button("Look for photos")) m_isSure = false, m_queue->find();
    }
    const int count = static_cast<int>(ticked().size());
    if (count == 0)
    {
        if (unchecked == 0 && m_queue->trouble().empty()) ImGui::TextDisabled("%s", "None is ticked. Those with a box can be.");
        return;
    }
    m_most = std::clamp(m_most, 1, count);
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::PushStyleColor(ImGuiCol_SliderGrab, PanelStyle::toImGui(Theme::color("best-brown")));
    ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, PanelStyle::toImGui(Theme::color("minor-title"), 0.8f));
    if (ImGui::SliderInt("##Most", &m_most, 1, count, std::format("The first %d of {} ticked", count).c_str(), ImGuiSliderFlags_AlwaysClamp)) m_isSure = false;
    ImGui::PopStyleColor(2);
    const LandmarkQueue::Price& one = m_queue->priceOfOne();
    ImGui::TextDisabled("About %s and %s of your Claude plan. That would be $%.0f at the prices of the API.", duration(one.minutes * m_most).c_str(), tokens(one.tokens * m_most).c_str(), std::max(one.dollars * m_most, 1.0));
    if (!m_isSure)
    {
        if (ImGui::Button(m_most == 1 ? "Make it" : std::format("Make {}", m_most).c_str())) goOn();
        return;
    }
    ImGui::TextUnformatted("Shall your agent start?");
    if (ImGui::Button("Yes, make them")) goOn();
    ImGui::SameLine();
    if (ImGui::Button("Not now")) m_isSure = false;
}

void Scene_Landmarks::drawVerdict(const Landmark& landmark)
{
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "%s", landmark.name.c_str());
    if (isMade(landmark)) ImGui::TextDisabled("%s", "It is made.");
    else if (const SharedAsset* asset = shared(landmark)) ImGui::TextUnformatted(std::format("{} has shared one.", asset->maker).c_str());
    else if (const LandmarkQueue::Known* one = known(landmark))
    {
        const std::string& state = one->state;
        const char* words = state == "good" ? "Good photos" : state == "fair" ? "One good view, the rest is guessed" : state == "poor" ? "No good photos" : state == "out" ? "It can't be made yet"
                          : state == "failed" ? "It did not work" : state == "skipped" ? "You left it out" : "Nobody has looked for photos yet";
        ImGui::TextUnformatted((words + (one->why.empty() ? std::string(".") : ": " + one->why)).c_str());
    }
    drawPicture(landmark);
}

void Scene_Landmarks::drawWork()
{
    if (!m_queue->isAbout(m_region)) ImGui::TextUnformatted(("Busy with the landmarks of " + m_queue->regionName()).c_str());
    const float done = m_queue->of() > 0 ? static_cast<float>(std::max(m_queue->number() - 1, 0)) / static_cast<float>(m_queue->of()) : 0.0f;
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, PanelStyle::toImGui(MAKING));
    ImGui::ProgressBar(done, { -1.0f, 0.0f }, m_queue->of() > 0 ? std::format("{} of {}", m_queue->number(), m_queue->of()).c_str() : "");
    ImGui::PopStyleColor();
    const auto now = std::ranges::find(m_landmarks, m_queue->id(), &Landmark::id);
    if (now != m_landmarks.end()) ImGui::TextUnformatted(now->name.c_str());
    if (!m_queue->paused().empty()) ImGui::TextUnformatted(m_queue->paused().c_str());
    else ImGui::TextUnformatted((m_queue->progress() + std::string(static_cast<int>(ImGui::GetTime() * 2.0) % 4, '.')).c_str());
    ImGui::TextDisabled("%s. You can leave, and play meanwhile. It goes on from here if you stop it or close the game.", m_queue->took().c_str());
    if (ImGui::Button("Stop")) m_queue->stop(), lookAtShelf();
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
