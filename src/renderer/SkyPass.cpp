#include "renderer/SkyPass.h"
#include "core/Assets.h"
#include "renderer/Clouds.h"
#include "renderer/ShaderLocations.h"
#include "renderer/WaterSurface.h"

#include <iostream>

SkyPass::SkyPass()
    : m_skyProgram(Assets::Instance().getGLProgram("Sky"))
{
    initializeSkyCubemap();
    initMoonTexture();
}

SkyPass::~SkyPass()
{
    glDeleteTextures(1, &m_moonTexture);
}

void SkyPass::initializeSkyCubemap()
{

    m_skyCubemapHandle = Assets::Instance().getCubemap("NightSky");
    m_skyCubemapReady  = (m_skyCubemapHandle != 0);

    if (!m_skyCubemapReady)
        std::cerr << "Sky cubemap 'NightSky' not found in Assets; falling back to procedural sky." << std::endl;
}

void SkyPass::initMoonTexture()
{
    // SFML can pad its textures to power-of-two sizes, which would put empty space
    // inside the 0..1 range that the sky shader samples.
    const sf::Image image = Assets::Instance().getTexture("Moon").copyToImage();

    glGenTextures(1, &m_moonTexture);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.getSize().x, image.getSize().y, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());
    glGenerateMipmap(GL_TEXTURE_2D); // The moon is much smaller on screen than its image
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void SkyPass::render(sf::Vector2u windowSize, const Astro::State& astro, const Clouds& clouds, GLuint fullscreenVAO)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, windowSize.x, windowSize.y);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Uniforms::useProgram(m_skyProgram);

    // 1. Send Remaining Celestial Structural Data
    glUniform1i(Uniforms::SkyShared::UseSkyCubemap, m_skyCubemapReady);
    glUniformMatrix3fv(Uniforms::SkyShared::StarRotationMatrix, 1, GL_FALSE, &astro.starRotationMatrix[0]);
    
    // 2. Bind Texture Units Deterministically
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_skyCubemapReady ? m_skyCubemapHandle : 0);
    glUniform1i(Uniforms::SkyShared::Cubemap, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glUniform1i(Uniforms::SkyShared::MoonTexture, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, clouds.image());
    glUniform1i(Uniforms::SkyShared::CloudImage, 2);

    // 3. Procedural Draw Call
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    // Cleanup active bindings
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    Uniforms::useProgram(0);
}

void SkyPass::renderMap(WaterSurface& water, const Astro::State& astro, const Clouds& clouds, GLuint fullscreenVAO)
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    water.beginSkyMap();
    glUniform1i(Uniforms::SkyShared::UseSkyCubemap, m_skyCubemapReady);
    glUniformMatrix3fv(Uniforms::SkyShared::StarRotationMatrix, 1, GL_FALSE, &astro.starRotationMatrix[0]);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_skyCubemapReady ? m_skyCubemapHandle : 0);
    glUniform1i(Uniforms::SkyShared::Cubemap, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glUniform1i(Uniforms::SkyShared::MoonTexture, 1);

    clouds.bindShapes(2, 3);

    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_3D, 0);
    for (int unit = 2; unit >= 1; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    water.endSkyMap();
    Uniforms::useProgram(0);
}
