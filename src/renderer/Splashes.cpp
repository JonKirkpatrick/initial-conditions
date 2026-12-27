#include "renderer/Splashes.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <iostream>

namespace {

constexpr int         MAP_SIZE   = 1024;
constexpr std::size_t MOST_RINGS = 1024;
constexpr std::size_t MOST_DROPS = 4096;
constexpr float       GRAVITY    = 9.81f;

/// Two vec4 for each instance.
void setUpInstances(GLuint vao, GLuint buffer)
{
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (int i = 0; i < 2; ++i)
    {
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, 2 * sizeof(glm::vec4),
                              reinterpret_cast<const void*>(i * sizeof(glm::vec4)));
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void drawInstances(GLuint vao, GLuint buffer, const std::vector<glm::vec4>& instances)
{
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, instances.size() * sizeof(glm::vec4), instances.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(instances.size() / 2));
    glBindVertexArray(0);
}

} // namespace

Splashes::Splashes()
    : m_ringProgram(Assets::Instance().getGLProgram("SplashRing"))
    , m_dropProgram(Assets::Instance().getGLProgram("SplashDrop"))
{
    glGenTextures(1, &m_map);
    glBindTexture(GL_TEXTURE_2D, m_map);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, MAP_SIZE, MAP_SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (GLEW_EXT_texture_filter_anisotropic)
    {
        GLfloat most = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(most, 4.0f));
    }

    glGenFramebuffers(1, &m_mapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_mapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_map, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Splash map framebuffer is incomplete" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenVertexArrays(1, &m_ringVAO);
    glGenBuffers(1, &m_ringBuffer);
    setUpInstances(m_ringVAO, m_ringBuffer);
    glGenVertexArrays(1, &m_dropVAO);
    glGenBuffers(1, &m_dropBuffer);
    setUpInstances(m_dropVAO, m_dropBuffer);
}

Splashes::~Splashes()
{
    const GLuint buffers[] = { m_ringBuffer, m_dropBuffer };
    const GLuint vaos[]    = { m_ringVAO, m_dropVAO };
    glDeleteBuffers(2, buffers);
    glDeleteVertexArrays(2, vaos);
    glDeleteTextures(1, &m_map);
    glDeleteFramebuffers(1, &m_mapFBO);
}

void Splashes::addRing(const Ring& ring)
{
    if (m_rings.size() >= MOST_RINGS) m_rings.erase(m_rings.begin()); // The oldest
    m_rings.push_back(ring);
}

void Splashes::splash(const glm::dvec3& place, float size, float speed)
{
    const float force = std::min(speed / 6.0f, 1.0f);
    addRing({ { place.x, place.z }, size, 0.35f + 0.40f * force, 0.35f + 0.25f * force, 3.5f + size });

    // Water is thrown up all around, higher the faster and larger the thing is
    std::uniform_real_distribution<float> share(0.0f, 1.0f);
    const float reach = speed * std::min(0.5f + 0.4f * size, 1.0f);
    const int   count = std::min(static_cast<int>(20.0f + 50.0f * speed * size), 350);
    for (int i = 0; i < count && m_drops.size() < MOST_DROPS; ++i)
    {
        const float     angle = share(m_rng) * glm::two_pi<float>();
        const glm::vec3 out(std::cos(angle), 0.0f, std::sin(angle));
        const float     up    = reach * (0.25f + 0.75f * share(m_rng));
        const float     away  = reach * (0.15f + 0.35f * share(m_rng));
        const float     small = share(m_rng);
        m_drops.push_back({ glm::vec3(place) + out * (size * (0.6f + 0.4f * share(m_rng))),
                            (0.008f + 0.04f * small * small * small * small) * std::sqrt(size),
                            out * away + glm::vec3(0.0f, up, 0.0f), static_cast<float>(place.y) });
    }
}

void Splashes::stir(const glm::dvec3& place, float size, float speed)
{
    addRing({ { place.x, place.z }, size * 0.8f, std::min(0.10f + 0.25f * speed, 0.45f),
              glm::clamp(speed * 0.45f - 0.15f, 0.0f, 0.5f), 2.5f + size });
}

void Splashes::update(float dt)
{
    for (Ring& ring : m_rings) ring.age += dt;
    std::erase_if(m_rings, [](const Ring& ring) { return ring.age > ring.life; });

    for (Drop& drop : m_drops)
    {
        // Air slows small drops most
        drop.velocity *= std::exp(-dt * 0.012f / drop.size);
        drop.velocity.y -= GRAVITY * dt;
        drop.position += drop.velocity * dt;
    }
    std::erase_if(m_drops, [](const Drop& drop) { return drop.position.y < drop.surface - 0.1f; });
}

void Splashes::renderMap(const glm::vec2& cameraXZ)
{
    if (m_rings.empty() && m_mapIsEmpty) return;

    // In whole texels, so that rings do not shimmer while the camera moves
    constexpr float TEXEL = 2.0f * REACH / MAP_SIZE;
    m_centre = glm::round(cameraXZ / TEXEL) * TEXEL;

    std::vector<glm::vec4> instances;
    instances.reserve(m_rings.size() * 2);
    for (const Ring& ring : m_rings)
    {
        instances.emplace_back(glm::vec2(ring.place - glm::dvec2(m_centre)), ring.size, ring.age);
        instances.emplace_back(ring.strength, ring.foam, ring.life, 0.0f);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_mapFBO);
    glViewport(0, 0, MAP_SIZE, MAP_SIZE);
    constexpr GLfloat NOTHING[] = { 0.0f, 0.0f, 0.0f, 0.0f };
    glClearBufferfv(GL_COLOR, 0, NOTHING);
    if (!instances.empty())
    {
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        Uniforms::useProgram(m_ringProgram);
        glUniform1f(Uniforms::SplashRing::Reach, REACH);
        drawInstances(m_ringVAO, m_ringBuffer, instances);
        Uniforms::useProgram(0);
        glDisable(GL_BLEND);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_map);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    m_mapIsEmpty = m_rings.empty();
}

void Splashes::bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, m_map);
    glUniform1i(Uniforms::Ocean::SplashMap, unit);
    glUniform3f(Uniforms::Ocean::SplashArea, m_centre.x, m_centre.y, REACH);
}

void Splashes::drawDrops(const glm::vec3& nightAmbientFloor) const
{
    if (m_drops.empty()) return;

    std::vector<glm::vec4> instances;
    instances.reserve(m_drops.size() * 2);
    for (const Drop& drop : m_drops)
    {
        instances.emplace_back(drop.position, drop.size);
        instances.emplace_back(drop.velocity, 0.0f);
    }

    glDepthMask(GL_FALSE);
    Uniforms::useProgram(m_dropProgram);
    glUniform3fv(Uniforms::SplashDrop::NightAmbientFloor, 1, &nightAmbientFloor[0]);
    drawInstances(m_dropVAO, m_dropBuffer, instances);
    glDepthMask(GL_TRUE);
}
