#include "renderer/Clouds.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <numeric>
#include <vector>

namespace {

// ================== Noise that repeats without a seam ==================

/// Always gives the same numbers, so that every machine has the same clouds.
std::uint32_t scramble(int x, int y, int z, std::uint32_t seed)
{
    std::uint32_t h = seed + static_cast<std::uint32_t>(x) * 0x8da6b343u
                           + static_cast<std::uint32_t>(y) * 0xd8163841u
                           + static_cast<std::uint32_t>(z) * 0xcb1ab31fu;
    h = (h ^ (h >> 16)) * 0x7feb352du;
    h = (h ^ (h >> 15)) * 0x846ca68bu;
    return h ^ (h >> 16);
}

float randomShare(int x, int y, int z, std::uint32_t seed)
{
    return static_cast<float>(scramble(x, y, z, seed) >> 8) / 16777216.0f;
}

int wrap(int i, int cells)
{
    return ((i % cells) + cells) % cells;
}

/// Smooth hills and valleys, about -1 to 1. Position is in tiles, which have `cells` cells a side.
float hills(glm::vec2 position, int cells, std::uint32_t seed)
{
    const glm::vec2 p     = position * static_cast<float>(cells);
    const glm::vec2 cell  = glm::floor(p);
    const glm::vec2 local = p - cell;
    const glm::vec2 blend = local * local * local * (local * (local * 6.0f - 15.0f) + 10.0f);

    const auto corner = [&](int dx, int dy) {
        const float angle = 6.2831853f * randomShare(wrap(int(cell.x) + dx, cells), wrap(int(cell.y) + dy, cells), 0, seed);
        return std::cos(angle) * (local.x - dx) + std::sin(angle) * (local.y - dy);
    };
    return 1.4f * glm::mix(glm::mix(corner(0, 0), corner(1, 0), blend.x),
                           glm::mix(corner(0, 1), corner(1, 1), blend.x), blend.y);
}

/// Round billows packed together: 1 in the middle of one, falling towards 0 between them.
float billows(glm::vec3 position, int cells, bool flat, std::uint32_t seed)
{
    const glm::vec3 p    = position * static_cast<float>(cells);
    const glm::vec3 cell = glm::floor(p);
    float nearest = 4.0f;
    for (int dz = flat ? 0 : -1; dz <= (flat ? 0 : 1); ++dz)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const glm::vec3 at = cell + glm::vec3(dx, dy, dz);
                const int x = wrap(int(at.x), cells), y = wrap(int(at.y), cells), z = flat ? 0 : wrap(int(at.z), cells);
                const glm::vec3 middle = at + glm::vec3(randomShare(x, y, z, seed), randomShare(x, y, z, seed + 1),
                                                        flat ? 0.0f : randomShare(x, y, z, seed + 2));
                const glm::vec3 away = middle - p;
                nearest = std::min(nearest, glm::dot(away, away));
            }
    return 1.0f - std::min(std::sqrt(nearest), 1.0f);
}

/// Replaces each value by the share of all values that are smaller, so that they spread evenly.
void spreadEvenly(std::vector<float>& values)
{
    std::vector<std::uint32_t> order(values.size());
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) {
        return values[a] != values[b] ? values[a] < values[b] : a < b;
    });
    for (std::size_t rank = 0; rank < order.size(); ++rank)
        values[order[rank]] = static_cast<float>(rank) / static_cast<float>(order.size() - 1);
}

void setFiltering(GLenum target, GLint wrapping)
{
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, wrapping);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, wrapping);
    if (target == GL_TEXTURE_3D) glTexParameteri(target, GL_TEXTURE_WRAP_R, wrapping);
}

void makeTarget(GLuint& texture, GLuint& framebuffer, GLint internalFormat, GLenum format, int width, int height)
{
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, GL_FLOAT, nullptr);
    setFiltering(GL_TEXTURE_2D, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Cloud framebuffer is incomplete" << std::endl;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

} // namespace

Clouds::Clouds(unsigned int viewportWidth, unsigned int viewportHeight)
    : m_cloudProgram(Assets::Instance().getGLProgram("Clouds"))
    , m_shadowProgram(Assets::Instance().getGLProgram("CloudShadow"))
    , m_imageWidth(std::max(1u, viewportWidth / 2))
    , m_imageHeight(std::max(1u, viewportHeight / 2))
{
    makeWeather();
    makeShape();
    makeTarget(m_image, m_imageFBO, GL_RGBA16F, GL_RGBA, m_imageWidth, m_imageHeight);
    makeTarget(m_shadow, m_shadowFBO, GL_R8, GL_RED, SHADOW_SIZE, SHADOW_SIZE);
}

Clouds::~Clouds()
{
    const GLuint textures[]     = { m_weather, m_shape, m_image, m_shadow };
    const GLuint framebuffers[] = { m_imageFBO, m_shadowFBO };
    glDeleteTextures(4, textures);
    glDeleteFramebuffers(2, framebuffers);
}

void Clouds::makeWeather()
{
    std::vector<float> cloudiness(WEATHER_SIZE * WEATHER_SIZE), height(cloudiness.size());

    #pragma omp parallel for schedule(static)
    for (int y = 0; y < WEATHER_SIZE; ++y)
        for (int x = 0; x < WEATHER_SIZE; ++x)
        {
            const glm::vec2 p = (glm::vec2(x, y) + 0.5f) / static_cast<float>(WEATHER_SIZE);

            float sum = 0.0f, share = 0.5f;
            for (int cells = 4; cells <= 64; cells *= 2, share *= 0.55f)
                sum += share * hills(p, cells, 100 + cells);

            const float heaps = 0.6f * billows(glm::vec3(p, 0.0f), 13, true, 7) + 0.4f * billows(glm::vec3(p, 0.0f), 29, true, 8);
            cloudiness[y * WEATHER_SIZE + x] = sum + 0.75f * heaps;
            height[y * WEATHER_SIZE + x]     = hills(p, 5, 900) + 0.5f * hills(p, 11, 901);
        }

    // With the values spread evenly, a cover of 40% fills about 40% of the sky
    spreadEvenly(cloudiness);
    spreadEvenly(height);

    std::vector<std::uint16_t> pixels(cloudiness.size() * 2);
    for (std::size_t i = 0; i < cloudiness.size(); ++i)
    {
        pixels[i * 2]     = static_cast<std::uint16_t>(cloudiness[i] * 65535.0f);
        pixels[i * 2 + 1] = static_cast<std::uint16_t>(height[i] * 65535.0f);
    }

    glGenTextures(1, &m_weather);
    glBindTexture(GL_TEXTURE_2D, m_weather);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16, WEATHER_SIZE, WEATHER_SIZE, 0, GL_RG, GL_UNSIGNED_SHORT, pixels.data());
    setFiltering(GL_TEXTURE_2D, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Clouds::makeShape()
{
    std::vector<float> values(SHAPE_SIZE * SHAPE_SIZE * SHAPE_SIZE);

    #pragma omp parallel for schedule(static)
    for (int z = 0; z < SHAPE_SIZE; ++z)
        for (int y = 0; y < SHAPE_SIZE; ++y)
            for (int x = 0; x < SHAPE_SIZE; ++x)
            {
                const glm::vec3 p = (glm::vec3(x, y, z) + 0.5f) / static_cast<float>(SHAPE_SIZE);
                values[(z * SHAPE_SIZE + y) * SHAPE_SIZE + x] = 0.55f * billows(p, 5, false, 20)
                                                              + 0.30f * billows(p, 11, false, 30)
                                                              + 0.15f * billows(p, 22, false, 40);
            }

    const auto [lowest, highest] = std::minmax_element(values.begin(), values.end());
    const float low = *lowest, range = *highest - *lowest;
    std::vector<std::uint8_t> pixels(values.size());
    std::transform(values.begin(), values.end(), pixels.begin(), [&](float value) {
        return static_cast<std::uint8_t>((value - low) / range * 255.0f + 0.5f);
    });

    glGenTextures(1, &m_shape);
    glBindTexture(GL_TEXTURE_3D, m_shape);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_R8, SHAPE_SIZE, SHAPE_SIZE, SHAPE_SIZE, 0, GL_RED, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    setFiltering(GL_TEXTURE_3D, GL_REPEAT);
    glBindTexture(GL_TEXTURE_3D, 0);
}

void Clouds::drift(float dt, const glm::vec2& windDirection, float windSpeed)
{
    constexpr double FASTER_ALOFT = 4.0; // Wind at the clouds, compared with the ground
    constexpr double RISING       = 0.6; // Metres a second, which slowly changes their shapes

    // Both wrap where the noise repeats, so that they stay precise however long the game runs
    const float length = glm::length(windDirection);
    if (length > 0.001f)
        m_offset -= glm::dvec2(windDirection / length) * (windSpeed * FASTER_ALOFT * dt);
    m_offset -= glm::floor(m_offset / WEATHER_TILE) * WEATHER_TILE;
    m_rise    = std::fmod(m_rise + RISING * dt, SHAPE_TILE);
}

glm::vec2 Clouds::shadowCentre(const glm::vec3& cameraPos, const glm::vec3& sunDirection)
{
    // Must match alongSunToSeaLevel. Whole texels keep the shadows from shimmering
    constexpr float LOWEST_SHADOW_SUN = 0.08f;
    constexpr float TEXEL = SHADOW_SPAN / SHADOW_SIZE;
    const glm::vec2 towardsSun(sunDirection.x, sunDirection.z);
    const glm::vec2 atSeaLevel = glm::vec2(cameraPos.x, cameraPos.z)
                               - towardsSun / std::max(sunDirection.y, LOWEST_SHADOW_SUN) * cameraPos.y;
    return glm::floor(atSeaLevel / TEXEL) * TEXEL;
}

void Clouds::render(GLuint depthTexture, GLuint fullscreenVAO)
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glBindVertexArray(fullscreenVAO);

    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glViewport(0, 0, SHADOW_SIZE, SHADOW_SIZE);
    Uniforms::useProgram(m_shadowProgram);
    bindShapes(0, 1);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, m_imageFBO);
    glViewport(0, 0, m_imageWidth, m_imageHeight);
    Uniforms::useProgram(m_cloudProgram);
    bindShapes(0, 1);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, depthTexture);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 2);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_3D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    Uniforms::useProgram(0);
}

void Clouds::bind(int weatherUnit, int shadowUnit) const
{
    glActiveTexture(GL_TEXTURE0 + weatherUnit);
    glBindTexture(GL_TEXTURE_2D, m_weather);
    glUniform1i(Uniforms::CloudShared::Weather, weatherUnit);

    glActiveTexture(GL_TEXTURE0 + shadowUnit);
    glBindTexture(GL_TEXTURE_2D, m_shadow);
    glUniform1i(Uniforms::CloudShared::ShadowMap, shadowUnit);
}

void Clouds::bindShapes(int weatherUnit, int shapeUnit) const
{
    glActiveTexture(GL_TEXTURE0 + weatherUnit);
    glBindTexture(GL_TEXTURE_2D, m_weather);
    glUniform1i(Uniforms::CloudShared::Weather, weatherUnit);

    glActiveTexture(GL_TEXTURE0 + shapeUnit);
    glBindTexture(GL_TEXTURE_3D, m_shape);
    glUniform1i(Uniforms::CloudShared::Shape, shapeUnit);
}
