#include "renderer/WaterSurface.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <random>
#include <vector>

WaterSurface::WaterSurface()
    : m_skyMapProgram(Assets::Instance().getGLProgram("SkyMap"))
{
    makeRipples();
    makeSkyMap();
}

WaterSurface::~WaterSurface()
{
    const GLuint textures[] = { m_ripples, m_skyMap };
    glDeleteTextures(2, textures);
    glDeleteFramebuffers(1, &m_skyMapFBO);
}

void WaterSurface::makeRipples()
{
    constexpr int   WAVES  = 72;
    constexpr float CIRCLE = 6.2831853f;

    // Each wave fits the tile a whole number of times. They run roughly along x, within about 60
    // degrees. The generator's raw numbers are the same on every machine
    struct Ripple { int x, y; float slopeX, slopeY, phase; };
    std::mt19937 random(11);
    const auto share = [&random] { return static_cast<float>(random() >> 8) / 16777216.0f; };

    std::vector<Ripple> ripples;
    while (ripples.size() < WAVES)
    {
        const float count   = 3.0f * std::pow(12.0f, share()); // 3 to 36 to a tile
        const float heading = (share() + share() - 1.0f) * 1.1f;
        const int   x       = static_cast<int>(std::lround(count * std::cos(heading)));
        const int   y       = static_cast<int>(std::lround(count * std::sin(heading)));
        const float length  = std::hypot(static_cast<float>(x), static_cast<float>(y));

        // Together their slopes have a mean square of 1
        const float slope = std::sqrt(2.0f / WAVES);
        ripples.push_back({ x, y, slope * x / length, slope * y / length, CIRCLE * share() });
    }

    std::vector<float> pixels(RIPPLES_SIZE * RIPPLES_SIZE * 4);
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < RIPPLES_SIZE; ++y)
        for (int x = 0; x < RIPPLES_SIZE; ++x)
        {
            float slopeX = 0.0f, slopeY = 0.0f;
            for (const Ripple& r : ripples)
            {
                const int   turns = (r.x * x + r.y * y) % RIPPLES_SIZE;
                const float wave  = std::cos(CIRCLE * turns / RIPPLES_SIZE + r.phase);
                slopeX += r.slopeX * wave;
                slopeY += r.slopeY * wave;
            }
            float* pixel = &pixels[(y * RIPPLES_SIZE + x) * 4];
            pixel[0] = slopeX;
            pixel[1] = slopeY;
            pixel[2] = slopeX * slopeX + slopeY * slopeY;
            pixel[3] = 1.0f;
        }

    glGenTextures(1, &m_ripples);
    glBindTexture(GL_TEXTURE_2D, m_ripples);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, RIPPLES_SIZE, RIPPLES_SIZE, 0, GL_RGBA, GL_FLOAT, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    // Water is mostly seen at a slant, which blurs too much without this
    if (GLEW_EXT_texture_filter_anisotropic)
    {
        GLfloat most = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(most, 4.0f));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::makeSkyMap()
{
    glGenTextures(1, &m_skyMap);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SKY_MAP_SIZE, SKY_MAP_SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenFramebuffers(1, &m_skyMapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_skyMapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_skyMap, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Sky map framebuffer is incomplete" << std::endl;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::beginSkyMap()
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_skyMapFBO);
    glViewport(0, 0, SKY_MAP_SIZE, SKY_MAP_SIZE);
    Uniforms::useProgram(m_skyMapProgram);
}

void WaterSurface::endSkyMap()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void WaterSurface::bind(int skyMapUnit, int ripplesUnit) const
{
    glActiveTexture(GL_TEXTURE0 + skyMapUnit);
    glBindTexture(GL_TEXTURE_2D, m_skyMap);
    glUniform1i(Uniforms::Ocean::SkyMap, skyMapUnit);

    glActiveTexture(GL_TEXTURE0 + ripplesUnit);
    glBindTexture(GL_TEXTURE_2D, m_ripples);
    glUniform1i(Uniforms::Ocean::Ripples, ripplesUnit);
}
