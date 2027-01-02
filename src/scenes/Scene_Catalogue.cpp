#include <GL/glew.h>
#include "scenes/Scene_Catalogue.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "environment/RegionFile.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_stdlib.h"
#include "ui/PanelStyle.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {

const sf::Color MINE(46, 110, 72);
constexpr ImGuiWindowFlags FIXED = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove
                                 | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;

std::string listOf(const std::vector<std::string>& words)
{
    std::string text;
    for (const std::string& word : words) text += (text.empty() ? "" : ", ") + word;
    return text;
}

/// Which side the recipe calls the front, as ModelPreview::View::around.
float frontOf(const std::string& path)
{
    std::ifstream file(path);
    const nlohmann::json recipe = nlohmann::json::parse(file, nullptr, false);
    const auto side = recipe.is_object() ? recipe.find("front") : recipe.end();
    if (!recipe.is_object() || side == recipe.end()) return 0.0f;
    return *side == "+x" ? glm::half_pi<float>() : *side == "-x" ? -glm::half_pi<float>() : *side == "+y" ? glm::pi<float>() : 0.0f; // +y is north there
}

} // namespace

Scene_Catalogue::Scene_Catalogue(GameEngine& game, std::shared_ptr<SharedLibrary> library, const std::vector<Location>& locations)
    : Scene(game)
    , m_library(std::move(library))
    , m_ofTheGame(loadLandmarkModels("landmarks.json"))
{
    registerAction(sf::Mouse::Button::Left, InputAction::LeftClick);
    registerAction(sf::Keyboard::Scancode::Escape, InputAction::Quit);
    registerAction(sf::Keyboard::Scancode::Enter, InputAction::Play);
    registerAction(sf::Keyboard::Scancode::Up, InputAction::Up);
    registerAction(sf::Keyboard::Scancode::Down, InputAction::Down);
    registerAction(sf::Keyboard::Scancode::Left, InputAction::MoveLeft);
    registerAction(sf::Keyboard::Scancode::Right, InputAction::MoveRight);
    registerAction(PadButton::Menu, InputAction::Quit);
    registerAction(PadButton::B, InputAction::Quit);
    registerAction(PadButton::A, InputAction::Play);
    registerAction(PadButton::X, InputAction::Action);
    registerAction(PadButton::PadUp, InputAction::Up);
    registerAction(PadButton::PadDown, InputAction::Down);
    registerAction(PadButton::PadLeft, InputAction::MoveLeft);
    registerAction(PadButton::PadRight, InputAction::MoveRight);

    for (const Location& location : locations)
    {
        try { m_regions.emplace_back(location.title, landmarksOf(RegionFile(location.land))); }
        catch (const std::exception& error) { std::cerr << error.what() << std::endl; }
    }
    m_library->refresh();
    look();
}

void Scene_Catalogue::onEnter()
{
    AudioManager::Instance().music.playExclusive(Assets::Instance().getMusic("MusicTitle"));
    m_lastTime = 0.0f;
}

void Scene_Catalogue::onExit()
{
    AudioManager::Instance().music.stopAll();
    m_isPressed = false;
    m_pad       = {};
}

bool Scene_Catalogue::isTyping() const { return ImGui::GetIO().WantTextInput; }

// -------------------------------------------------------------------------
// What there is
// -------------------------------------------------------------------------

void Scene_Catalogue::look()
{
    const Catalogue& catalogue = m_library->catalogue();
    m_homes.clear();
    for (const auto& [title, landmarks] : m_regions)
        for (const Landmark& landmark : landmarks)
            if (const SharedAsset* asset = catalogue.find(landmark))
            {
                Home& home = m_homes[asset->id];
                home.ids.insert(landmark.id);
                if (!std::ranges::contains(home.places, title)) home.places.push_back(title);
            }

    m_states.clear();
    const auto there = m_library->shelf().all();
    for (const SharedAsset& asset : catalogue.all())
    {
        State state = m_ofTheGame.contains(asset.id) ? State::OfTheGame : State::Here;
        if (state == State::Here)
            for (const std::string& id : idsOf(asset))
            {
                const int version = m_library->shelf().sharedVersion(id);
                if (!there.contains(id)) { state = State::Away; break; }
                if (version == 0) state = State::Own;
                else if (version < asset.version && state != State::Own) state = State::Older;
            }
        m_states[asset.id] = state;
    }
    std::erase_if(m_textures, [](const auto& one) { return one.second == nullptr; }); // There may be one now
    filter();
}

std::set<std::string> Scene_Catalogue::idsOf(const SharedAsset& asset) const
{
    const auto home = m_homes.find(asset.id);
    return home == m_homes.end() ? std::set<std::string>{ asset.id } : home->second.ids;
}

Scene_Catalogue::State Scene_Catalogue::stateOf(const SharedAsset& asset) const
{
    const auto found = m_states.find(asset.id);
    return found == m_states.end() ? State::Away : found->second;
}

void Scene_Catalogue::filter()
{
    m_found = m_library->catalogue().search(m_search, m_tag);
    if (m_isOnlyMine) std::erase_if(m_found, [&](std::size_t i) { return !m_homes.contains(m_library->catalogue().all()[i].id); });
}

const SharedAsset* Scene_Catalogue::selected() const
{
    const auto& all   = m_library->catalogue().all();
    const auto  found = std::ranges::find(all, m_selected, &SharedAsset::id);
    return found == all.end() ? nullptr : &*found;
}

void Scene_Catalogue::select(std::size_t index)
{
    if (index >= m_found.size()) return;
    const SharedAsset& asset = m_library->catalogue().all()[m_found[index]];
    if (m_selected == asset.id) return;
    m_selected   = asset.id;
    m_isToScroll = true;
    if (m_isSeeing) see();
}

void Scene_Catalogue::step(int by)
{
    if (m_found.empty()) return;
    const auto& all   = m_library->catalogue().all();
    const auto  now   = std::ranges::find_if(m_found, [&](std::size_t i) { return all[i].id == m_selected; });
    const int   count = static_cast<int>(m_found.size());
    select(now == m_found.end() ? 0 : static_cast<std::size_t>(std::clamp(static_cast<int>(now - m_found.begin()) + by, 0, count - 1)));
}

// -------------------------------------------------------------------------
// What the player does
// -------------------------------------------------------------------------

void Scene_Catalogue::see()
{
    const SharedAsset* asset = selected();
    if (!asset) return;
    m_isSeeing  = true;
    m_isTurning = true;
    m_view      = {};
    m_seen.clear();
    m_preview.clear();
    m_library->get(*asset); // update() shows it once it is here
}

void Scene_Catalogue::keep()
{
    const SharedAsset* asset = selected();
    if (!asset || m_library->isGetting(*asset) || stateOf(*asset) == State::OfTheGame || stateOf(*asset) == State::Here) return;
    for (const std::string& id : idsOf(*asset)) m_library->keep(*asset, id);
}

void Scene_Catalogue::goBack()
{
    if (m_isSeeing) m_isSeeing = m_isPressed = false, m_isToScroll = true, m_seen.clear(), m_preview.clear();
    else m_next = [this] { m_game.changeScene("MENU", nullptr, true, false); };
}

void Scene_Catalogue::sDoAction(const Action& action)
{
    const glm::vec2 mouse(action.pos().x, action.pos().y);
    if (action.name() == InputAction::LeftClick && action.type() == "END") m_isPressed = false;
    if (action.type() != "START") return;

    if (action.name() == InputAction::Quit) goBack();
    else if (action.name() == InputAction::Play) { if (!m_isSeeing) see(); }
    else if (action.name() == InputAction::Action) keep();
    else if (action.name() == InputAction::MoveLeft)  step(-1);
    else if (action.name() == InputAction::MoveRight) step(1);
    else if (action.name() == InputAction::Up)   step(m_isSeeing ? -1 : -m_columns);
    else if (action.name() == InputAction::Down) step(m_isSeeing ? 1 : m_columns);
    else if (!m_isSeeing) return; // The pictures are ImGui's
    else if (action.name() == InputAction::MouseWheelScroll)
    {
        if (m_mouse.x < static_cast<float>(width()) - panelWidth()) m_view.away *= std::exp(-action.scrollDelta() * 0.12f);
    }
    else if (action.name() == InputAction::LeftClick)
    {
        m_mouse     = mouse;
        m_isPressed = m_mouse.x < static_cast<float>(width()) - panelWidth();
        m_isTurning = m_isTurning && !m_isPressed;
    }
    else if (action.name() == InputAction::MouseMove)
    {
        const glm::vec2 by = (mouse - m_mouse) / static_cast<float>(height());
        m_mouse = mouse;
        if (!m_isPressed) return;
        constexpr float TURNS = 3.0f; // Radians for the height of the screen
        m_view.around -= by.x * TURNS;
        m_view.up     += by.y * TURNS;
    }
    m_view.keepInside();
}

void Scene_Catalogue::update()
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
    if (m_library->update()) look();

    if (const SharedAsset* asset = selected(); m_isSeeing && asset)
    {
        const std::string folder = m_library->folderOf(*asset).string();
        if (!folder.empty() && m_seen != folder)
        {
            m_seen = folder;
            constexpr float ASIDE = 0.7f; // Radians from straight ahead, as in its picture
            const float front = frontOf(folder + "/recipe.json");
            m_view.around = front + ASIDE;
            m_preview.show(folder + "/model.glb", front);
        }
        constexpr float SLOWLY = 0.18f, TURN = 2.2f, ZOOM = 1.2f; // Radians per second, and how quickly it zooms
        if (m_pad.right.x != 0.0f || m_pad.right.y != 0.0f) m_isTurning = false;
        if (m_isTurning) m_view.around += SLOWLY * dt;
        m_view.around -= m_pad.right.x * TURN * dt;
        m_view.up     += m_pad.right.y * TURN * dt;
        m_view.away   *= std::exp((m_pad.brake - m_pad.gas) * ZOOM * dt);
        m_view.keepInside();
    }
    const PanelStyle style(m_game.readingFont(), 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    if (!m_isSeeing) drawPictures();
    drawPanel();
    ImGui::PopStyleVar();
}

// -------------------------------------------------------------------------
// The pictures
// -------------------------------------------------------------------------

sf::Texture* Scene_Catalogue::pictureOf(const SharedAsset& asset)
{
    constexpr std::size_t MOST = 400;
    const auto found = m_textures.find(asset.id);
    if (found != m_textures.end()) return found->second.get();
    if (m_textures.size() >= MOST) m_textures.clear(); // Those in sight are back at once
    std::unique_ptr<sf::Texture> texture;
    const std::string& bytes = m_library->picture(asset);
    if (sf::Image image; !bytes.empty() && image.loadFromMemory(bytes.data(), bytes.size()))
    {
        texture = std::make_unique<sf::Texture>(image);
        texture->setSmooth(true);
    }
    return m_textures.emplace(asset.id, std::move(texture)).first->second.get();
}

void Scene_Catalogue::drawPictures()
{
    const float wide = static_cast<float>(width()) - panelWidth(), unit = static_cast<float>(height()) / 1080.0f;
    ImGui::SetNextWindowPos({ 0.0f, 0.0f });
    ImGui::SetNextWindowSize({ wide, static_cast<float>(height()) });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.13f, 0.17f, 0.22f, 1.0f));
    ImGui::Begin("##Pictures", nullptr, FIXED);
    const float line = ImGui::GetTextLineHeight(), gap = 16.0f * unit, room = ImGui::GetContentRegionAvail().x;
    m_columns = std::max(static_cast<int>((room + gap) / (330.0f * unit + gap)), 1);
    const ImVec2 picture((room - gap * static_cast<float>(m_columns - 1)) / static_cast<float>(m_columns), 0.0f);
    const float  tall = picture.x * 0.75f;
    ImDrawList*  draw = ImGui::GetWindowDrawList();
    const auto&  all  = m_library->catalogue().all();
    if (m_found.empty())
        ImGui::TextDisabled("%s", m_library->isRefreshing() ? "Getting the catalogue" : all.empty() ? "The catalogue isn't here yet." : "Nobody has shared one like that yet.");

    for (std::size_t i = 0; i < m_found.size(); ++i)
    {
        const SharedAsset& asset = all[m_found[i]];
        const int          column = static_cast<int>(i) % m_columns;
        if (column > 0) ImGui::SameLine(0.0f, gap);
        const ImVec2 at = ImGui::GetCursorScreenPos(), end{ at.x + picture.x, at.y + tall + line * 1.35f };
        ImGui::PushID(asset.id.c_str());
        const bool isPicked = ImGui::InvisibleButton("##One", { picture.x, end.y - at.y }), isOver = ImGui::IsItemHovered(), isSelected = m_selected == asset.id;
        ImGui::PopID();
        if (m_isToScroll && isSelected) ImGui::SetScrollHereY(), m_isToScroll = false;
        if (isPicked)
        {
            if (isSelected) see();
            else select(i), m_isToScroll = false;
        }
        if (!ImGui::IsItemVisible()) continue;
        draw->AddRectFilled(at, end, IM_COL32(255, 255, 255, isSelected ? 60 : isOver ? 36 : 18), 8.0f * unit);
        if (sf::Texture* texture = pictureOf(asset)) draw->AddImageRounded(static_cast<ImTextureID>(texture->getNativeHandle()), at, { end.x, at.y + tall }, { 0, 0 }, { 1, 1 }, IM_COL32_WHITE, 8.0f * unit, ImDrawFlags_RoundCornersTop);
        if (isSelected) draw->AddRect(at, end, ImGui::GetColorU32(PanelStyle::toImGui(Theme::color("major-title"))), 8.0f * unit, 0, 3.0f * unit);
        if (const State state = stateOf(asset); state != State::Away)
        {
            const ImVec2 middle{ end.x - line * 0.7f, at.y + line * 0.7f };
            draw->AddCircleFilled(middle, line * 0.48f, IM_COL32_WHITE);
            draw->AddCircleFilled(middle, line * 0.40f, IM_COL32(MINE.r, MINE.g, MINE.b, 255));
            const ImVec2 tick[] = { { middle.x - line * 0.18f, middle.y }, { middle.x - line * 0.04f, middle.y + line * 0.15f }, { middle.x + line * 0.20f, middle.y - line * 0.15f } };
            draw->AddPolyline(tick, 3, IM_COL32_WHITE, 0, line * 0.10f);
        }
        draw->PushClipRect(at, { end.x - 8.0f * unit, end.y }, true);
        draw->AddText({ at.x + 10.0f * unit, at.y + tall + line * 0.15f }, ImGui::GetColorU32(ImGuiCol_Text), asset.title.c_str());
        draw->PopClipRect();
    }
    m_isToScroll = false;
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

// -------------------------------------------------------------------------
// The panel
// -------------------------------------------------------------------------

float Scene_Catalogue::panelWidth() const { return std::round(std::min(m_game.readingFont()->FontSize * 23.0f, static_cast<float>(width()) * 0.42f)); }

void Scene_Catalogue::drawPanel()
{
    ImGui::SetNextWindowPos({ static_cast<float>(width()) - panelWidth(), 0.0f });
    ImGui::SetNextWindowSize({ panelWidth(), static_cast<float>(height()) });
    ImGui::Begin("##Catalogue", nullptr, FIXED);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "%s", "Catalogue");
    const std::size_t count = m_library->catalogue().all().size();
    ImGui::TextDisabled("%s", m_library->isRefreshing() ? "Looking for new ones" : std::format("{} {} that players have shared", count, count == 1 ? "landmark" : "landmarks").c_str());
    if (!m_library->trouble().empty())
    {
        ImGui::TextUnformatted(("The newest catalogue could not be had. " + m_library->trouble()).c_str());
        if (ImGui::Button("Try again")) m_library->refresh();
    }

    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##Search", "A name, a place, a style", &m_search)) filter();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##Kind", m_tag.empty() ? "All kinds" : m_tag.c_str()))
    {
        if (ImGui::Selectable("All kinds", m_tag.empty())) m_tag.clear(), filter();
        for (const std::string& tag : m_library->catalogue().tags())
            if (ImGui::Selectable(tag.c_str(), m_tag == tag)) m_tag = tag, filter();
        ImGui::EndCombo();
    }
    if (ImGui::Checkbox("Only in my locations", &m_isOnlyMine)) filter();
    ImGui::Separator();

    if (const SharedAsset* asset = selected()) drawFacts(*asset);
    else ImGui::TextDisabled("%s", "Click one to read about it, and once more to see its model.");

    ImGui::Spacing();
    if (ImGui::Button(m_isSeeing ? "Back to the pictures" : "Back to the menu")) goBack();
    if (!m_library->localFolder().empty())
    {
        ImGui::SetWindowFontScale(0.62f);
        ImGui::TextDisabled("From %s", m_library->localFolder().c_str());
        ImGui::SetWindowFontScale(1.0f);
    }
    ImGui::PopTextWrapPos();
    ImGui::End();
}

void Scene_Catalogue::drawFacts(const SharedAsset& asset)
{
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "%s", asset.title.c_str());
    if (!asset.names.empty()) ImGui::TextUnformatted(("Also " + listOf(asset.names)).c_str());
    ImGui::TextUnformatted(asset.where.c_str());
    if (!asset.description.empty()) ImGui::TextUnformatted((asset.description + ".").c_str());
    if (!asset.style.empty()) ImGui::TextUnformatted(("Style: " + asset.style).c_str());
    ImGui::TextUnformatted(std::format("{:.0f} by {:.0f} m, {:.0f} m high", asset.size.x, asset.size.y, asset.size.z).c_str());
    ImGui::TextDisabled("%s", listOf(asset.tags).c_str());
    ImGui::TextDisabled("By %s, %s", asset.maker.c_str(), asset.licence.c_str());
    ImGui::Spacing();

    const State state = stateOf(asset);
    const auto  home  = m_homes.find(asset.id);
    const std::string places = home == m_homes.end() ? std::string() : listOf(home->second.places);
    if (state == State::OfTheGame) ImGui::TextUnformatted("The game comes with a model of it.");
    else if (places.empty()) ImGui::TextUnformatted("None of your locations has it yet. It will stand there as soon as one does.");
    else ImGui::TextUnformatted((state == State::Away ? "It belongs in " + places + "." : "It stands in " + places + ".").c_str());
    if (state == State::Own) ImGui::TextDisabled("%s", "You have one that your agent made. If you get this one, yours can be brought back.");
    if (const std::string why = m_library->whyNot(asset); !why.empty()) ImGui::TextUnformatted(why.c_str());

    if (m_library->isGetting(asset))
    {
        ImGui::TextUnformatted(("On its way" + std::string(static_cast<int>(ImGui::GetTime() * 2.0) % 4, '.')).c_str());
        return;
    }
    if (!m_isSeeing && ImGui::Button("See the model")) see();
    if (state == State::OfTheGame) return;
    if (state != State::Here)
    {
        if (!m_isSeeing) ImGui::SameLine();
        if (ImGui::Button(state == State::Older ? "Get the new version" : state == State::Own ? "Get this one" : "Get it")) keep();
        return;
    }
    if (!m_isSeeing) ImGui::SameLine();
    if (ImGui::Button("Put it away"))
    {
        for (const std::string& id : idsOf(asset)) m_library->shelf().putAway(id);
        look();
    }
}

void Scene_Catalogue::sRender()
{
    const sf::Vector2f size(static_cast<float>(width()) - panelWidth(), static_cast<float>(height()));
    const bool isShown = m_isSeeing && !m_preview.isEmpty();
    if (isShown) m_preview.render(m_view, { static_cast<int>(size.x), static_cast<int>(size.y) });
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(width()), static_cast<GLsizei>(height()));
    glClearColor(0.13f, 0.17f, 0.22f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (!isShown) return;
    Renderer2D& renderer = m_game.renderer2D();
    renderer.begin(m_game.window().getSize());
    renderer.drawRenderedTexture(m_preview.texture(), { { 0.0f, 0.0f }, size });
    renderer.end();
}
