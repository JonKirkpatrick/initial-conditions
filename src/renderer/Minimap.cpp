#include "renderer/Minimap.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/ShaderLocations.h"
#include "ui/Renderer2D.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>
#include <utility>

namespace {

// Pixels on a screen 1080 high
constexpr float MARGIN = 26.0f, BEZEL = 9.0f, CORNER = 20.0f, STRIP = 2.6f;

constexpr float BEHIND = 0.66f;  // Where the player is, from the top of the map to the bottom
constexpr glm::vec4 LIGHT{ 1.0f, 0.90f, 0.66f, 1.0f };
constexpr int SAMPLES = 4;

} // namespace

Minimap::Minimap(MapLook look)
    : m_look(std::move(look))
    , m_colours(m_look.day)
    , m_landProgram(Assets::Instance().getGLProgram("MiniMap"))
    , m_screenProgram(Assets::Instance().getGLProgram("MiniMapScreen"))
{
}

Minimap::~Minimap()
{
    remove(m_map);
    remove(m_screen);
    glDeleteFramebuffers(1, &m_smoothFramebuffer);
    glDeleteRenderbuffers(1, &m_smoothBuffer);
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
    m_roads.draw({ view.place, view.ahead, m_anchor, wanted, m_scale, m_pixel }, m_colours);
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
