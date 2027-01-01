#include "renderer/RegionMap.h"
#include "ui/Renderer2D.h"

#include <algorithm>
#include <iostream>

namespace {

constexpr double CLOSEST = 0.4; // Metres per pixel of a screen 1080 high
constexpr double AROUND  = 1.1; // How much more than the region fits, when all of it is shown
constexpr int    SAMPLES = 4;

} // namespace

// -------------------------------------------------------------------------
// The view
// -------------------------------------------------------------------------

double RegionView::furthest() const { return std::max(land.x / size.x, land.y / size.y) * AROUND; }

void RegionView::showAll()
{
    scale  = furthest();
    middle = land / 2.0;
}

void RegionView::keepInside()
{
    scale  = std::clamp(scale, std::min(CLOSEST / unit, furthest()), furthest());
    middle = glm::clamp(middle, glm::dvec2(0.0), land);
}

void RegionView::zoom(double factor, glm::dvec2 pixel)
{
    const glm::dvec2 under = toWorld(pixel);
    scale /= factor;
    keepInside();
    middle += under - toWorld(pixel);
    keepInside();
}

// -------------------------------------------------------------------------
// The map
// -------------------------------------------------------------------------

RegionMap::RegionMap(MapColours colours)
    : m_colours(std::move(colours))
{}

RegionMap::~RegionMap()
{
    glDeleteFramebuffers(1, &m_smoothFramebuffer);
    glDeleteFramebuffers(1, &m_framebuffer);
    glDeleteRenderbuffers(1, &m_smoothBuffer);
    glDeleteTextures(1, &m_texture);
}

void RegionMap::setLand(const LandPicture& land)
{
    const sf::Vector2u size(static_cast<unsigned>(land.width), static_cast<unsigned>(land.height));
    if (land.pixels.empty() || !m_land.resize(size)) return;
    m_land.update(land.pixels.data());
    m_land.setSmooth(true);
    (void)m_land.generateMipmap(); // So that it doesn't sparkle from afar
    m_from           = glm::vec2(-LandPicture::OVER);
    m_metresPerPixel = land.metresPerPixel;
    m_drawn.reset();
}

void RegionMap::setRoads(const std::vector<RibbonLine>& roads)
{
    m_roads.set(roads);
    m_drawn.reset();
}

void RegionMap::resize(glm::ivec2 size)
{
    m_size = size;
    if (m_texture == 0)
    {
        glGenTextures(1, &m_texture);
        glGenRenderbuffers(1, &m_smoothBuffer);
        glGenFramebuffers(1, &m_framebuffer);
        glGenFramebuffers(1, &m_smoothFramebuffer);
    }
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothBuffer);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, size.x, size.y);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    bool isComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_smoothBuffer);
    isComplete &= glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!isComplete) std::cerr << "Region map FBO incomplete!" << std::endl;
}

void RegionMap::render(const RegionView& view, Renderer2D& renderer)
{
    if (m_drawn == view) return;
    m_drawn = view;
    const glm::ivec2 size = glm::max(glm::ivec2(view.size), 1);
    if (size != m_size) resize(size);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glViewport(0, 0, size.x, size.y);
    constexpr float OUTSIDE = 0.55f; // What lies around the region is darker than its sea
    const glm::vec4 around = m_colours.parts[MapColours::Water] * OUTSIDE;
    glClearColor(around.r, around.g, around.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    if (m_metresPerPixel > 0.0f)
    {
        renderer.begin(sf::Vector2u(static_cast<unsigned>(size.x), static_cast<unsigned>(size.y)));
        sf::Sprite land(m_land);
        const glm::dvec2 from = view.toScreen(m_from);
        const float      grow = static_cast<float>(m_metresPerPixel / view.scale);
        land.setPosition({ static_cast<float>(from.x), static_cast<float>(from.y) });
        land.setScale({ grow, grow });
        renderer.draw(land);
        renderer.end();
    }
    glDisable(GL_BLEND);
    m_roads.draw({ .place = view.middle, .ahead = { 0.0f, -1.0f }, .anchor = view.size / 2.0, .size = view.size, .scale = static_cast<float>(view.scale),
                   .pixel = static_cast<float>(view.unit) }, m_colours);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_smoothFramebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_framebuffer);
    glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
