#include "renderer/Minimap.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "environment/RoadRibbon.h"
#include "environment/TerrainStreamer.h"
#include "renderer/ShaderLocations.h"
#include "ui/Renderer2D.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <utility>

namespace {

// Pixels on a screen 1080 high
constexpr float MARGIN = 26.0f, BEZEL = 9.0f, CORNER = 20.0f, STRIP = 2.6f;
constexpr float BORDER = 0.9f;                                // Around a road
constexpr std::array<float, 4> LEAST{ 0.7f, 1.3f, 1.8f, 2.3f }; // Half the width of a road, by its kind

constexpr float BEHIND = 0.66f;  // Where the player is, from the top of the map to the bottom
constexpr glm::vec4 LIGHT{ 1.0f, 0.90f, 0.66f, 1.0f };
constexpr int SAMPLES = 4;

struct RoadVertex
{
    glm::vec2 place, aside;
    float     half;
};

glm::vec2 flat(const glm::vec3& v) { return { v.x, v.z }; }

/// Without the points that hardly change the line between their neighbours.
std::vector<RibbonLine::Point> simpler(const std::vector<RibbonLine::Point>& points)
{
    constexpr float OFF = 0.6f; // Metres
    std::vector<RibbonLine::Point> kept{ points.front() };
    for (std::size_t from = 0, to = 2; to < points.size(); ++to)
    {
        const glm::vec2 a = flat(points[from].at), way = flat(points[to].at) - a;
        const float     length = std::max(glm::length(way), 1.0e-3f);
        const bool isStraight = std::all_of(points.begin() + from + 1, points.begin() + to, [&](const RibbonLine::Point& p)
        {
            const glm::vec2 off = flat(p.at) - a;
            return std::abs(off.x * way.y - off.y * way.x) / length < OFF;
        });
        if (isStraight) continue;
        from = to - 1;
        kept.push_back(points[from]);
    }
    kept.push_back(points.back());
    return kept;
}

} // namespace

Minimap::Minimap(MapLook look)
    : m_look(std::move(look))
    , m_colours(m_look.day)
    , m_landProgram(Assets::Instance().getGLProgram("MiniMap"))
    , m_roadProgram(Assets::Instance().getGLProgram("MiniMapRoad"))
    , m_screenProgram(Assets::Instance().getGLProgram("MiniMapScreen"))
{
    glGenVertexArrays(1, &m_roadVAO);
    glGenBuffers(1, &m_roadVBO);
    glBindVertexArray(m_roadVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_roadVBO);
    const auto attribute = [](GLuint location, GLint count, std::size_t offset)
    {
        glEnableVertexAttribArray(location);
        glVertexAttribPointer(location, count, GL_FLOAT, GL_FALSE, sizeof(RoadVertex), reinterpret_cast<const void*>(offset));
    };
    attribute(0, 2, offsetof(RoadVertex, place));
    attribute(1, 2, offsetof(RoadVertex, aside));
    attribute(2, 1, offsetof(RoadVertex, half));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Minimap::~Minimap()
{
    remove(m_map);
    remove(m_screen);
    glDeleteFramebuffers(1, &m_smoothFramebuffer);
    glDeleteRenderbuffers(1, &m_smoothBuffer);
    glDeleteVertexArrays(1, &m_roadVAO);
    glDeleteBuffers(1, &m_roadVBO);
}

void Minimap::remove(Target& target)
{
    glDeleteFramebuffers(1, &target.framebuffer);
    glDeleteTextures(1, &target.texture);
    target = {};
}

void Minimap::resize(Target& target, sf::Vector2u size)
{
    remove(target);
    target.size = size;
    glGenTextures(1, &target.texture);
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(size.x), static_cast<GLsizei>(size.y), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &target.framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, target.framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "Minimap FBO incomplete!" << std::endl;
}

void Minimap::resizeAll(sf::Vector2u map)
{
    const auto around = static_cast<unsigned int>(2.0f * m_margin);
    resize(m_map, map);
    resize(m_screen, { map.x + around, map.y + around });

    if (m_smoothFramebuffer == 0) glGenFramebuffers(1, &m_smoothFramebuffer);
    if (m_smoothBuffer == 0) glGenRenderbuffers(1, &m_smoothBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothBuffer);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, static_cast<GLsizei>(map.x), static_cast<GLsizei>(map.y));
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_smoothBuffer);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "Smooth minimap FBO incomplete!" << std::endl;
}

void Minimap::setRoads(const std::vector<RibbonLine>& roads)
{
    // Half their width, in metres. Landfall gives every kind of road one width: see WIDTHS and DIVIDED in its network.py
    constexpr float STREET = 3.2f, MAIN = 5.4f, HIGHWAY = 5.9f;
    constexpr int   ROUND  = 8; // Corners of the disc at each end, which fills the gaps where roads meet

    std::vector<RoadVertex> vertices;
    for (std::vector<Piece>& pieces : m_roads) pieces.clear();
    for (const RibbonLine& road : roads)
    {
        if (road.points.size() < 2) continue;
        const auto  points = simpler(road.points);
        const float half   = road.points[road.points.size() / 2].half;
        const Kind  kind   = !road.paved || half < STREET ? Path : half < MAIN ? Street : half < HIGHWAY ? Main : Highway;

        const auto first = static_cast<GLint>(vertices.size());
        std::vector<std::pair<RoadVertex, RoadVertex>> sides;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const auto way = [&](std::size_t from, std::size_t to)
            {
                const glm::vec2 along = flat(points[to].at) - flat(points[from].at);
                return along / std::max(glm::length(along), 1.0e-3f);
            };
            const glm::vec2 before = way(i == 0 ? 0 : i - 1, i == 0 ? 1 : i), after = i + 1 == points.size() ? before : way(i, i + 1);
            const glm::vec2 sum = before + after, along = glm::length(sum) > 0.1f ? glm::normalize(sum) : after;
            const glm::vec2 aside = glm::vec2(-along.y, along.x) / std::max(glm::dot(along, after), 0.5f); // A little further out in a bend
            const glm::vec2 at = flat(points[i].at);
            sides.push_back({ { at, aside, points[i].half }, { at, -aside, points[i].half } });
        }
        for (std::size_t i = 0; i + 1 < sides.size(); ++i)
            for (const RoadVertex& v : { sides[i].first, sides[i].second, sides[i + 1].first, sides[i + 1].first, sides[i].second, sides[i + 1].second })
                vertices.push_back(v);
        for (const RibbonLine::Point& end : { points.front(), points.back() })
            for (int i = 0; i < ROUND; ++i)
            {
                const auto rim = [&](int corner)
                {
                    const float angle = glm::two_pi<float>() * static_cast<float>(corner) / static_cast<float>(ROUND);
                    return RoadVertex{ flat(end.at), { std::cos(angle), std::sin(angle) }, end.half };
                };
                vertices.push_back({ flat(end.at), { 0.0f, 0.0f }, end.half });
                vertices.push_back(rim(i));
                vertices.push_back(rim(i + 1));
            }

        glm::vec2 low = flat(points.front().at), high = low;
        for (const RibbonLine::Point& p : points) low = glm::min(low, flat(p.at)), high = glm::max(high, flat(p.at));
        m_roads[kind].push_back({ first, static_cast<GLsizei>(vertices.size()) - first, 0.5f * (low + high), 0.5f * glm::distance(low, high) + 2.0f * half });
    }
    glBindBuffer(GL_ARRAY_BUFFER, m_roadVBO);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(RoadVertex)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void Minimap::render(const View& view, float dt, sf::Vector2u screenSize, TerrainStreamer& terrain, Renderer2D& renderer, GLuint fullscreenVAO)
{
    // Light and colours change little by little
    constexpr float NIGHTFALL = 1.2f, GLOWS = 7.0f; // Per second
    const auto share = [&](float rate) { return m_isNew ? 1.0f : 1.0f - std::exp(-rate * dt); };
    m_night += ((view.isDark ? 1.0f : 0.0f) - m_night) * share(NIGHTFALL);
    m_glow  += (view.lamp - m_glow) * share(GLOWS);
    m_isNew   = false;
    m_colours = MapColours::between(m_look.day, m_look.night, m_night);

    m_pixel = static_cast<float>(screenSize.y) / 1080.0f;
    const float     margin = std::ceil(MARGIN * m_pixel);
    const glm::vec2 wanted = glm::max(glm::round((view.isLarge ? m_look.large : m_look.small) * m_pixel), glm::vec2(8.0f));
    const sf::Vector2u size(static_cast<unsigned int>(wanted.x), static_cast<unsigned int>(wanted.y));
    if (size != m_map.size || margin != m_margin)
    {
        m_margin = margin;
        resizeAll(size);
    }
    m_scale  = m_look.metresPerPixel / m_pixel;
    m_anchor = glm::round(wanted * glm::vec2(0.5f, BEHIND));

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glViewport(0, 0, static_cast<GLsizei>(size.x), static_cast<GLsizei>(size.y));
    drawLand(view, terrain, fullscreenVAO);
    drawRoads(view);
    drawMarks(view, renderer);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_smoothFramebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_map.framebuffer);
    const auto width = static_cast<GLint>(size.x), height = static_cast<GLint>(size.y);
    glBlitFramebuffer(0, 0, width, height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_FRAMEBUFFER, m_screen.framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(m_screen.size.x), static_cast<GLsizei>(m_screen.size.y));
    drawFrame(fullscreenVAO);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Minimap::drawLand(const View& view, TerrainStreamer& terrain, GLuint fullscreenVAO) const
{
    Uniforms::useProgram(m_landProgram);
    glUniform2fv(Uniforms::MiniMap::Place, 1, glm::value_ptr(view.place));
    glUniform2fv(Uniforms::MiniMap::Ahead, 1, glm::value_ptr(view.ahead));
    glUniform2fv(Uniforms::MiniMap::Anchor, 1, glm::value_ptr(m_anchor));
    glUniform2f(Uniforms::MiniMap::Size, static_cast<float>(m_map.size.x), static_cast<float>(m_map.size.y));
    glUniform1f(Uniforms::MiniMap::Scale, m_scale);
    glUniform1f(Uniforms::MiniMap::SeaLevel, view.seaLevel);
    glUniform4fv(Uniforms::MiniMap::Water, 1, glm::value_ptr(m_colours.parts[MapColours::Water]));
    glUniform4fv(Uniforms::Terrain::CoverLooks, static_cast<GLsizei>(m_colours.cover.size()), glm::value_ptr(m_colours.cover[0]));

    const auto bind = [](GLint unit, GLuint texture, GLint location)
    {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(unit));
        glBindTexture(GL_TEXTURE_2D_ARRAY, texture);
        if (location >= 0) glUniform1i(location, unit);
    };
    // All before the first is bound, as an upload unbinds what the active unit holds
    const GLuint heights = terrain.getOrUploadArrayTexture();
    const GLuint water   = terrain.getOrUploadWaterArrayTexture();
    const GLuint cover   = terrain.getOrUploadCoverArrayTexture();
    bind(0, heights, Uniforms::SharedTerrain::TerrainHeightArray);
    bind(1, water, Uniforms::SharedTerrain::TerrainWaterArray);
    bind(2, cover, Uniforms::Terrain::TerrainCoverArray);

    const sf::Vector2f origin = terrain.getVisibleGridWorldOrigin();
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, origin.x, origin.y);
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution);
    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81, terrain.getActiveSliceUniforms().data());

    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    for (const GLint unit : { 2, 1, 0 }) bind(unit, 0, -1);
}

void Minimap::drawRoads(const View& view) const
{
    Uniforms::useProgram(m_roadProgram);
    glUniform2fv(Uniforms::MiniMap::Place, 1, glm::value_ptr(view.place));
    glUniform2fv(Uniforms::MiniMap::Ahead, 1, glm::value_ptr(view.ahead));
    glUniform2fv(Uniforms::MiniMap::Anchor, 1, glm::value_ptr(m_anchor));
    glUniform2f(Uniforms::MiniMap::Size, static_cast<float>(m_map.size.x), static_cast<float>(m_map.size.y));
    glUniform1f(Uniforms::MiniMap::Scale, m_scale);

    const float seen = glm::length(glm::max(m_anchor, glm::vec2(m_map.size.x, m_map.size.y) - m_anchor)) * m_scale; // Metres to its furthest corner
    std::array<std::vector<GLint>, KINDS>   firsts;
    std::array<std::vector<GLsizei>, KINDS> counts;
    for (std::size_t kind = 0; kind < KINDS; ++kind)
        for (const Piece& piece : m_roads[kind])
            if (glm::distance(piece.centre, view.place) < seen + piece.reach) firsts[kind].push_back(piece.first), counts[kind].push_back(piece.count);

    glBindVertexArray(m_roadVAO);
    const auto draw = [&](std::size_t kind, float border, MapColours::Part colour)
    {
        if (firsts[kind].empty()) return;
        glUniform1f(Uniforms::MiniMap::Least, LEAST[kind] * m_pixel);
        glUniform1f(Uniforms::MiniMap::Border, border);
        glUniform4fv(Uniforms::MiniMap::Colour, 1, glm::value_ptr(m_colours.parts[colour]));
        glMultiDrawArrays(GL_TRIANGLES, firsts[kind].data(), counts[kind].data(), static_cast<GLsizei>(firsts[kind].size()));
    };
    // All borders first, so that none crosses a road. Paths have none
    draw(Path, 0.0f, MapColours::Path);
    for (const Kind kind : { Street, Main, Highway }) draw(kind, BORDER * m_pixel, MapColours::Border);
    draw(Street, 0.0f, MapColours::Street);
    draw(Main, 0.0f, MapColours::Main);
    draw(Highway, 0.0f, MapColours::Highway);
    glBindVertexArray(0);
    Uniforms::useProgram(0);
}

void Minimap::drawMarks(const View& view, Renderer2D& renderer) const
{
    const auto colour = [&](MapColours::Part part)
    {
        const glm::vec4 c = m_colours.parts[part] * 255.0f;
        return sf::Color(static_cast<std::uint8_t>(c.r), static_cast<std::uint8_t>(c.g), static_cast<std::uint8_t>(c.b), static_cast<std::uint8_t>(c.a));
    };
    renderer.begin(m_map.size);

    // Home, or which way it is, at the edge
    const float     radius = 6.0f * m_pixel, inside = radius + 5.0f * m_pixel;
    const glm::vec2 right(-view.ahead.y, view.ahead.x), away = view.home - view.place, size(m_map.size.x, m_map.size.y);
    glm::vec2       offset = glm::vec2(glm::dot(away, right), -glm::dot(away, view.ahead)) / m_scale;
    const glm::vec2 room   = glm::mix(m_anchor, size - m_anchor, glm::vec2(glm::greaterThan(offset, glm::vec2(0.0f)))) - inside;
    const glm::vec2 over   = glm::abs(offset) / glm::max(room, glm::vec2(1.0f));
    offset /= std::max({ over.x, over.y, 1.0f });
    sf::CircleShape home(radius, 6);
    home.setOrigin({ radius, radius });
    home.setPosition({ m_anchor.x + offset.x, m_anchor.y + offset.y });
    home.setFillColor(colour(MapColours::Home));
    home.setOutlineThickness(1.6f * m_pixel);
    home.setOutlineColor(colour(MapColours::Label));
    renderer.draw(home);

    // The player: an arrow in two halves, since only convex shapes can be filled
    const auto half = [&](float side, float grow, MapColours::Part part)
    {
        sf::ConvexShape arrow(3);
        arrow.setPoint(0, { 0.0f, (-11.0f - 2.4f * grow) * m_pixel });
        arrow.setPoint(1, { side * (8.0f + 2.2f * grow) * m_pixel, (8.0f + 1.8f * grow) * m_pixel });
        arrow.setPoint(2, { 0.0f, (4.0f + 1.6f * grow) * m_pixel });
        arrow.setPosition({ m_anchor.x, m_anchor.y });
        arrow.setFillColor(colour(part));
        renderer.draw(arrow);
    };
    for (const float side : { -1.0f, 1.0f }) half(side, 1.0f, MapColours::Label);
    for (const float side : { -1.0f, 1.0f }) half(side, 0.0f, MapColours::Player);
    renderer.end();
}

void Minimap::drawFrame(GLuint fullscreenVAO) const
{
    glDisable(GL_BLEND);
    Uniforms::useProgram(m_screenProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_map.texture);
    glUniform1i(Uniforms::Blit::InputTex, 0);
    glUniform2f(Uniforms::MiniMap::Size, static_cast<float>(m_map.size.x), static_cast<float>(m_map.size.y));
    glUniform4f(Uniforms::MiniMap::Frame, m_margin, BEZEL * m_pixel, CORNER * m_pixel, STRIP * m_pixel);
    glUniform1f(Uniforms::MiniMap::Glow, m_glow);
    glUniform4fv(Uniforms::MiniMap::Colour, 1, glm::value_ptr(LIGHT));
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    Uniforms::useProgram(0);
}
